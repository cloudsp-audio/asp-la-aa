// SANITY bands for the first audible build (plan task la-aa-S1-S2-T03), not accuracy thresholds.
// Level conversions and the gain-reduction measurement are in LevelingMeter.h.
#include "devices/la-aa/BehaviourMap.h"
#include "devices/la-aa/LevelingMeter.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace leveling_meter;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kRate = 48000.0;
constexpr double kToneHz = 1000.0;

double largestStep(const std::vector<float> &samples, std::size_t from, std::size_t to) {
    double largest = 0.0;
    for (std::size_t i = from; i < to; ++i)
        largest = std::max(largest, std::abs(static_cast<double>(samples[i]) -
                                             static_cast<double>(samples[i - 1])));
    return largest;
}

} // namespace

TEST_CASE("la_aa_loop: a rested device outputs exact silence", "[sanity]") {
    const auto device = makeDevice({.peakReduction = 100.0, .limit = true, .gain = 100.0}, kRate);
    const std::vector<float> out = renderTone(*device, kRate, kToneHz, {{0.0, 1.0}});
    CHECK(std::all_of(out.begin(), out.end(), [](float sample) { return sample == 0.0f; }));
}

TEST_CASE("la_aa_loop: gain structure without compression", "[sanity]") {
    const auto unitGainDb = [](double gain, double inputDbm) {
        const std::vector<double> peak = {peakForDbm(inputDbm)};
        return outputDbm(staircasePeaks({.gain = gain}, kRate, kToneHz, peak, 1.0)[0]) - inputDbm;
    };
    // The reference plugin, on the plugin's own line, quiet tone.
    const auto pluginGainDb = [](double gain) {
        return gainToDb(staircasePeaks({.gain = gain, .line = LevelingAmpConfig{}}, kRate, kToneHz,
                                       {dbToGain(-30.0)}, 1.0)[0]) +
               30.0;
    };
    const double full = pluginGainDb(100.0);
    CHECK_THAT(full, WithinAbs(35.06, 2.0));
    CHECK_THAT(pluginGainDb(50.0) - full, WithinAbs(14.50 - 35.06, 1.0));
    const double half = unitGainDb(50.0, -40.0);
    // PEAK REDUCTION 0 gives no gain reduction: the gain is the same at every level.
    for (const double inputDbm : {-20.0, -10.0, 0.0}) {
        INFO(inputDbm << " dBm in");
        CHECK_THAT(unitGainDb(50.0, inputDbm) - half, WithinAbs(0.0, 0.1));
    }
}

TEST_CASE("la_aa_loop: settled, steady and equal at every sample rate", "[sanity]") {
    const double peak = peakForDbm(5.0);
    for (const bool limit : {false, true})
        for (const double peakReduction : {50.0, 100.0}) {
            INFO("PEAK REDUCTION " << peakReduction << ", limit " << limit);
            const Settings settings{.peakReduction = peakReduction, .limit = limit};
            std::vector<double> reductions;
            for (const double rate : {44100.0, 96000.0, 192000.0}) {
                INFO("sample rate " << rate);
                reductions.push_back(settledReductionDb(settings, rate, kToneHz, peak));

                const auto device = makeDevice(settings, rate);
                const std::vector<float> out = renderTone(*device, rate, kToneHz, {{peak, 5.0}});
                std::vector<double> lastSecondDb;
                for (int i = 0; i < 100; ++i)
                    lastSecondDb.push_back(gainToDb(tonePeak(
                        out, out.size() - samplesFor(rate, 0.01 * i), 0.01, kToneHz, rate)));
                const auto [low, high] =
                    std::minmax_element(lastSecondDb.begin(), lastSecondDb.end());
                CHECK(*high - *low <= 0.3);

                // Conductance flipping every sample would mirror the tone at rate / 2.
                const double tone = tonePeak(out, out.size(), 0.1, kToneHz, rate);
                const double mirror = tonePeak(out, out.size(), 0.1, 0.5 * rate - kToneHz, rate);
                INFO("mirror of the tone at half the sample rate " << gainToDb(mirror / tone)
                                                                   << " dBc");
                CHECK(mirror <= 0.001 * tone);
            }
            INFO("reduction " << reductions[0] << ", " << reductions[1] << ", " << reductions[2]
                              << " dB");
            CHECK_THAT(reductions[0], WithinAbs(reductions[2], 0.5));
            CHECK_THAT(reductions[1], WithinAbs(reductions[2], 0.5));
        }
}

TEST_CASE("la_aa_loop: gain reduction rises with level and with PEAK REDUCTION", "[sanity]") {
    for (const bool limit : {false, true}) {
        INFO("limit " << limit);
        const std::vector<double> byLevel =
            staircaseReductionDb({.peakReduction = 65.0, .limit = limit}, kRate, kToneHz,
                                 peaksForDbm(levelRange(-30.0, 15.0, 5.0)), 3.0);
        for (std::size_t i = 1; i < byLevel.size(); ++i) {
            INFO("level step " << i);
            CHECK(byLevel[i] >= byLevel[i - 1] - 0.05);
        }
        CHECK(byLevel.front() < 1.0);
        CHECK(byLevel.back() > 6.0);

        double previous = 0.0;
        for (const double dial : {20.0, 40.0, 60.0, 80.0, 100.0}) {
            INFO("PEAK REDUCTION " << dial);
            const double reduction = settledReductionDb({.peakReduction = dial, .limit = limit},
                                                        kRate, kToneHz, peakForDbm(0.0));
            CHECK(reduction >= previous - 0.05);
            previous = reduction;
        }
        // The unit can reach more than 40 dB [SVC-1].
        CHECK(previous > 15.0);
    }
}

TEST_CASE("la_aa_loop: LIMIT lies in the region of the factory limiter curve", "[sanity]") {
    // [SVC-3 p8], read by eye, 30 dB of gain. Its PEAK REDUCTION was not published; the dial
    // position is assumed and the light law still untuned, so the band is very wide.
    const std::vector<double> inputDbm = {-20.0, -15.0, -10.0, -5.0, 2.5};
    const double factoryDbm[] = {5.0, 5.5, 5.5, 5.5, 5.6};
    const std::vector<double> reduction = staircaseReductionDb(
        {.peakReduction = kFactoryDial, .limit = true}, kRate, kToneHz, peaksForDbm(inputDbm), 4.0);
    for (std::size_t i = 0; i < inputDbm.size(); ++i) {
        INFO(inputDbm[i] << " dBm in");
        CHECK_THAT(reduction[i], WithinAbs(inputDbm[i] + 30.0 - factoryDbm[i], 6.0));
    }
}

// The harness DC check averages 2 s of tone and noise, so the slow settling of the output coupling
// alone can decide its result. Whole cycles of a settled tone show what the device itself adds: the
// side-chain clips unevenly, so a missing high-pass would leave DC here.
TEST_CASE("la_aa_loop: a settled tone carries no DC", "[sanity]") {
    for (const double hz : {50.0, 1000.0}) {
        INFO(hz << " Hz");
        const auto device = makeDevice({.peakReduction = 80.0, .limit = true}, kRate);
        const std::vector<float> out = renderTone(*device, kRate, hz, {{dbToGain(-6.0), 5.0}});
        double sum = 0.0;
        for (std::size_t i = out.size() - samplesFor(kRate, 1.0); i < out.size(); ++i)
            sum += static_cast<double>(out[i]);
        // dsp-metrics "DC": at most -90 dBFS.
        CHECK(gainToDb(std::abs(sum) / kRate + 1e-12) <= -90.0);
    }
}

TEST_CASE("la_aa_loop: GAIN does not change the compression", "[sanity]") {
    const auto reductionAtGain = [](double gain) {
        return settledReductionDb({.peakReduction = 65.0, .gain = gain}, kRate, kToneHz,
                                  peakForDbm(0.0));
    };
    // Up to about +6 dBm out without compression: higher settings also reach the amplifier's knee.
    const double at30 = reductionAtGain(30.0);
    CHECK_THAT(reductionAtGain(10.0), WithinAbs(at30, 0.02));
    CHECK_THAT(reductionAtGain(50.0), WithinAbs(at30, 0.02));
}

TEST_CASE("la_aa_loop: COMPRESS and LIMIT split only at deep reduction", "[sanity]") {
    constexpr double stepDb = 2.5;
    const std::vector<double> inputDbm = levelRange(-35.0, 7.5, stepDb);
    const auto reductionFor = [&](bool limit) {
        return staircaseReductionDb({.peakReduction = kFactoryDial, .limit = limit}, kRate, kToneHz,
                                    peaksForDbm(inputDbm), 3.0);
    };
    const std::vector<double> compress = reductionFor(false);
    const std::vector<double> limit = reductionFor(true);
    int deepSteps = 0;
    double compressRise = 0.0;
    double limitRise = 0.0;
    for (std::size_t i = 0; i < inputDbm.size(); ++i) {
        INFO(inputDbm[i] << " dBm in");
        // Within about 1 dB of each other below 6 to 8 dB of reduction (spec §4 S2, SW3).
        if (std::max(compress[i], limit[i]) < 6.0)
            CHECK_THAT(compress[i], WithinAbs(limit[i], 1.5));
        if (i > 0 && std::min(compress[i - 1], limit[i - 1]) > 15.0) {
            ++deepSteps;
            compressRise += stepDb - (compress[i] - compress[i - 1]);
            limitRise += stepDb - (limit[i] - limit[i - 1]);
        }
    }
    INFO("output rise over " << deepSteps << " steps above 15 dB of reduction: COMPRESS "
                             << compressRise << " dB, LIMIT " << limitRise << " dB");
    REQUIRE(deepSteps >= 2);
    CHECK(limitRise < compressRise - 0.5);
}

TEST_CASE("la_aa_loop: release is slower after a longer burst", "[sanity]") {
    // 0 / +12 / 0 dBu bursts as in [PAPER-10]. Only the order and the rough size are checked: the
    // published times after 5 / 1 / 0.3 s [PAPER-13] belong to about 23 dB of reduction and are
    // used in la_aa_history_map. PEAK REDUCTION is set as for that unit, so that 0 dBu stays just
    // below threshold: above it the cell's memory would be part-filled before the burst.
    const double dial = leveling_map::realUnitDial(kRate);
    constexpr double window = 0.002;
    constexpr double lead = 2.0;
    const auto indexAt = [](double seconds) {
        return static_cast<std::size_t>(std::lround(seconds / window)) - 1;
    };
    const auto releaseSeconds = [&](double burstSeconds) {
        const std::vector<double> envelope = reductionEnvelopeDb(
            {.peakReduction = dial}, kRate, kToneHz,
            {{peakForDbu(0.0), lead}, {peakForDbu(12.0), burstSeconds}, {peakForDbu(0.0), 15.0}},
            window);
        const double before = envelope[indexAt(lead)];
        const std::size_t burstEnd = indexAt(lead + burstSeconds);
        INFO("burst " << burstSeconds << " s: reduction " << before << " dB before, "
                      << envelope[burstEnd] << " dB at its end");
        CHECK(envelope[burstEnd] > before + 2.0);
        return secondsTo63Percent(envelope, burstEnd, before, window);
    };
    const double after5 = releaseSeconds(5.0);
    const double after1 = releaseSeconds(1.0);
    const double after03 = releaseSeconds(0.3);
    INFO("63 % release after 5 / 1 / 0.3 s: " << after5 << " / " << after1 << " / " << after03
                                              << " s");
    CHECK(after5 > after1);
    CHECK(after1 > after03);
    CHECK(after5 > 1.5 * after03);
    CHECK(after5 > 0.1);
    CHECK(after5 < 10.0);
}

TEST_CASE("la_aa_loop: sidechain_hf lowers the bass drive", "[sanity]") {
    // R37 at 1 Mohm takes about 10 dB of side-chain level at 200 Hz [SIM-1].
    const auto reductionAt200Hz = [](double sidechainHf) {
        return settledReductionDb({.peakReduction = 65.0, .sidechainHf = sidechainHf}, kRate, 200.0,
                                  peakForDbm(0.0));
    };
    CHECK(reductionAt200Hz(10.0) < reductionAt200Hz(0.0) - 1.0);
}

TEST_CASE("la_aa_loop: moving controls do not depend on the block size", "[sanity]") {
    constexpr std::size_t changeEvery = 448; // a multiple of every block size below
    constexpr std::size_t changes = 100;
    const std::vector<float> input =
        analog_test::sine(kRate, changes * changeEvery, 440.0, peakForDbm(0.0));
    const auto render = [&](std::size_t blockSize) {
        const auto device = makeDevice({.peakReduction = 60.0}, kRate);
        std::vector<float> out = input;
        for (std::size_t done = 0; done < out.size(); done += blockSize) {
            if (done % changeEvery == 0) {
                const std::size_t turn = done / changeEvery;
                device->setParameter("peak_reduction", 50.0 + 5.0 * static_cast<double>(turn % 9));
                device->setParameter("gain", 40.0 + 7.0 * static_cast<double>(turn % 5));
                device->setParameter("mode", static_cast<double>(turn % 2));
                device->setParameter("sidechain_hf", static_cast<double>(3 * turn % 10));
            }
            float *channel = out.data() + done;
            device->process(&channel, 1, static_cast<int>(blockSize));
        }
        return out;
    };
    const std::vector<float> reference = render(changeEvery);
    for (const std::size_t blockSize : {1, 7, 64}) {
        INFO("block size " << blockSize);
        CHECK(render(blockSize) == reference);
    }
}

TEST_CASE("la_aa_loop: GAIN glides instead of jumping", "[sanity]") {
    constexpr std::size_t change = 24120; // 50.25 periods of 100 Hz: the tone is at its peak
    constexpr std::size_t block = 120;
    const auto device = makeDevice({.gain = 40.0}, kRate);
    std::vector<float> out = analog_test::sine(kRate, 48000, 100.0, peakForDbm(0.0));
    for (std::size_t done = 0; done < out.size(); done += block) {
        if (done == change)
            device->setParameter("gain", 60.0);
        float *channel = out.data() + done;
        device->process(&channel, 1, static_cast<int>(block));
    }
    // No sample-to-sample step beyond what the tone makes at the louder setting, plus 20 %.
    CHECK(largestStep(out, change - block, 30000) <= 1.2 * largestStep(out, 42000, 48000));
}
