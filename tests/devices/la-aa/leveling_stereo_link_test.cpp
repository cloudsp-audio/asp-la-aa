// Two linked channels (plan task la-aa-S1-S2-T15, spec §4 P5). Each channel has its own
// side-chain and the louder one drives both cells: in the reference plugin a quieter or silent
// other side changes the reduction of the loud one by 0 dB.
//
// The reduction is read from an equal quiet tone on both channels in the gaps of the programme. A
// cell conducts a little more at a higher voltage, so during the programme two channels of
// different level differ slightly even with equal cells.
#include "devices/la-aa/LevelingMeter.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <iostream>
#include <memory>
#include <numbers>
#include <vector>

using namespace leveling_meter;
using analog::la_aa::LevelingAmpConfig;
using analog_test::Channel;
using analog_test::Rng;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kRate = 48000.0;
constexpr double kToneHz = 1000.0;
constexpr double kLoudPeak = 0.5;
constexpr double kEqualDb = 0.01;
// dsp-metrics "Static transfer curve".
constexpr double kStaticDb = 0.5;

constexpr int kPhrases = 8;
constexpr double kPhraseSeconds = 0.5;
constexpr double kGapSeconds = 0.06;
constexpr double kGapReadingSeconds = 0.02;
constexpr double kProbePeak = 0.005;

using Stereo = std::array<Channel, 2>;

std::unique_ptr<LevelingAmp> makeDevice(double peakReduction, bool linked, int channels) {
    LevelingAmpConfig config;
    config.stereoLink = linked;
    auto device = std::make_unique<LevelingAmp>(config);
    device->setParameter("peak_reduction", peakReduction);
    device->setParameter("gain", 20.0);
    device->prepare(kRate, 512, channels);
    return device;
}

Stereo renderStereo(LevelingAmp &device, Stereo io) {
    constexpr std::size_t block = 512;
    for (std::size_t done = 0; done < io[0].size(); done += block) {
        float *const channels[] = {io[0].data() + done, io[1].data() + done};
        device.process(channels, 2, static_cast<int>(std::min(block, io[0].size() - done)));
    }
    return io;
}

Channel renderMono(LevelingAmp &device, Channel io) {
    constexpr std::size_t block = 512;
    for (std::size_t done = 0; done < io.size(); done += block) {
        float *channel = io.data() + done;
        device.process(&channel, 1, static_cast<int>(std::min(block, io.size() - done)));
    }
    return io;
}

// Phrases of `signal` with gaps that hold only the probe tone.
Channel phrased(const Channel &signal, double scale) {
    const std::size_t phrase = samplesFor(kRate, kPhraseSeconds);
    const std::size_t gap = samplesFor(kRate, kGapSeconds);
    const Channel probe = analog_test::sine(kRate, gap, kToneHz, kProbePeak);
    Channel out;
    for (std::size_t i = 0; i < kPhrases; ++i) {
        for (std::size_t n = 0; n < phrase; ++n)
            out.push_back(static_cast<float>(scale * signal[i * phrase + n]));
        out.insert(out.end(), probe.begin(), probe.end());
    }
    return out;
}

constexpr double kProgrammeSeconds = kPhrases * kPhraseSeconds;

Channel tone() {
    return analog_test::sine(kRate, samplesFor(kRate, kProgrammeSeconds), kToneHz, kLoudPeak);
}

// Noise with more bass than treble and a level that jumps by up to 20 dB every 125 ms.
Channel musicLikeNoise(std::uint64_t seed) {
    Rng rng(seed);
    Channel out(samplesFor(kRate, kProgrammeSeconds));
    const std::size_t note = samplesFor(kRate, 0.125);
    double bass = 0.0;
    double level = 0.0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (i % note == 0)
            level = dbToGain(rng.uniform(-20.0, 0.0));
        const double white = rng.uniform(-1.0, 1.0);
        bass += 0.05 * (white - bass);
        out[i] = static_cast<float>(kLoudPeak * level * std::clamp(3.0 * bass, -1.0, 1.0));
    }
    return out;
}

// Level of the probe at the end of a gap. The Hann window keeps out what the coupling capacitors
// still release after a loud phrase.
double probeDb(const Channel &out, int gap) {
    const std::size_t end = static_cast<std::size_t>(gap + 1) *
                            (samplesFor(kRate, kPhraseSeconds) + samplesFor(kRate, kGapSeconds));
    const std::size_t count = samplesFor(kRate, kGapReadingSeconds);
    std::complex<double> sum = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        const double turn = 2.0 * std::numbers::pi * static_cast<double>(i);
        const double hann = 1.0 - std::cos(turn / static_cast<double>(count));
        sum += hann * static_cast<double>(out[end - count + i]) *
               std::polar(1.0, -turn * kToneHz / kRate);
    }
    return gainToDb(std::abs(sum));
}

struct GapReductions {
    std::array<std::vector<double>, 2> db;
};

GapReductions measureGaps(const Stereo &input, bool linked) {
    const Stereo open = renderStereo(*makeDevice(0.0, linked, 2), input);
    const Stereo reduced = renderStereo(*makeDevice(80.0, linked, 2), input);
    GapReductions result;
    for (std::size_t channel = 0; channel < 2; ++channel)
        for (int gap = 0; gap < kPhrases; ++gap)
            result.db[channel].push_back(probeDb(open[channel], gap) -
                                         probeDb(reduced[channel], gap));
    return result;
}

double largestDifferenceDb(const GapReductions &gaps) {
    double largest = 0.0;
    for (std::size_t i = 0; i < gaps.db[0].size(); ++i)
        largest = std::max(largest, std::abs(gaps.db[0][i] - gaps.db[1][i]));
    return largest;
}

} // namespace

TEST_CASE("la_aa_stereo_link: the link is on by default", "[gate]") {
    CHECK(LevelingAmpConfig{}.stereoLink);
}

TEST_CASE("la_aa_stereo_link: both channels get the same reduction", "[gate]") {
    struct Case {
        const char *name;
        Stereo input;
    };
    const Channel noise = musicLikeNoise(1);
    const Case cases[] = {
        {"left 12 dB louder", {phrased(tone(), 1.0), phrased(tone(), dbToGain(-12.0))}},
        {"left only", {phrased(tone(), 1.0), phrased(tone(), 0.0)}},
        {"music-like noise, different on each side",
         {phrased(noise, 1.0), phrased(musicLikeNoise(2), 0.5)}},
    };
    for (const Case &item : cases) {
        const GapReductions linked = measureGaps(item.input, true);
        const GapReductions separate = measureGaps(item.input, false);
        const double deepest = *std::max_element(linked.db[0].begin(), linked.db[0].end());
        std::cout << item.name << ": deepest " << deepest << " dB, channels differ by "
                  << largestDifferenceDb(linked) << " dB, without the link by "
                  << largestDifferenceDb(separate) << " dB\n";
        INFO(item.name);
        CHECK(largestDifferenceDb(linked) <= kEqualDb);
        // Otherwise the comparison would show nothing.
        CHECK(deepest > 3.0);
        CHECK(largestDifferenceDb(separate) > 1.0);
    }
}

TEST_CASE("la_aa_stereo_link: the louder channel drives the cells", "[gate]") {
    for (const double right : {1.0, dbToGain(-12.0), 0.0}) {
        const GapReductions stereo =
            measureGaps({phrased(tone(), 1.0), phrased(tone(), right)}, true);
        const Channel louder = phrased(tone(), 1.0);
        const GapReductions mono = measureGaps({louder, louder}, true);
        for (std::size_t i = 0; i < stereo.db[0].size(); ++i) {
            INFO("right at " << right << " of left, gap " << i);
            CHECK_THAT(stereo.db[0][i], WithinAbs(mono.db[0][i], kStaticDb));
        }
    }
}

TEST_CASE("la_aa_stereo_link: two identical channels equal mono", "[gate]") {
    const Channel input = phrased(musicLikeNoise(3), 1.0);
    const Channel mono = renderMono(*makeDevice(80.0, true, 1), input);
    const Stereo stereo = renderStereo(*makeDevice(80.0, true, 2), {input, input});
    CHECK(stereo[0] == mono);
    CHECK(stereo[1] == mono);
}

TEST_CASE("la_aa_stereo_link: opposite polarity at equal level keeps the drive", "[gate]") {
    const GapReductions same = measureGaps({phrased(tone(), 1.0), phrased(tone(), 1.0)}, true);
    const GapReductions opposite = measureGaps({phrased(tone(), 1.0), phrased(tone(), -1.0)}, true);
    for (std::size_t i = 0; i < same.db[0].size(); ++i) {
        INFO("gap " << i << ": " << same.db[0][i] << " dB with equal polarity");
        CHECK(same.db[0][i] > 3.0);
        CHECK_THAT(opposite.db[0][i], WithinAbs(same.db[0][i], 0.1));
        CHECK_THAT(opposite.db[1][i], WithinAbs(same.db[1][i], 0.1));
    }
}

TEST_CASE("la_aa_stereo_link: without the link the channels are separate", "[gate]") {
    const Channel quiet = phrased(musicLikeNoise(4), 0.25);
    const Channel loud = phrased(musicLikeNoise(5), 1.0);
    const Stereo together = renderStereo(*makeDevice(80.0, false, 2), {loud, quiet});
    CHECK(together[0] == renderMono(*makeDevice(80.0, false, 1), loud));
    CHECK(together[1] == renderMono(*makeDevice(80.0, false, 1), quiet));
}
