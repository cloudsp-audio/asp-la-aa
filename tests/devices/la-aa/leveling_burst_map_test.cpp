// Gate on attack and release of the reference plugin (plan task la-aa-S1-S2-T13).
//
// Limits: dsp-metrics "Envelope error", +/-0.5 dB, and "Time constants", +/-10 %.
#include "devices/la-aa/BehaviourMap.h"
#include "devices/la-aa/ReferencePluginTargets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <vector>

using namespace leveling_map;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kRate = 48000.0;
constexpr double kEnvelopeDb = 0.5;
constexpr double kTimeRatio = 0.10;
constexpr double kLead = 0.5;
constexpr double kTail = 5.0;
constexpr double kBurstSeconds[] = {0.01, 0.1, 1.0};

// The reader of the measurement: gain by least squares over the cycle around every sample.
std::vector<double> reductionTrack(const TonePair &pair) {
    const std::size_t cycle = samplesFor(kRate, 1.0 / kToneHz);
    std::vector<double> cross(pair.open.size() + 1, 0.0), power(pair.open.size() + 1, 0.0);
    for (std::size_t i = 0; i < pair.open.size(); ++i) {
        const double open = pair.open[i];
        cross[i + 1] = cross[i] + open * static_cast<double>(pair.reduced[i]);
        power[i + 1] = power[i] + open * open;
    }
    std::vector<double> track;
    for (std::size_t i = 0; i < pair.open.size(); ++i) {
        const std::size_t from = i > cycle / 2 ? i - cycle / 2 : 0;
        const std::size_t to = std::min(i + cycle / 2, pair.open.size());
        track.push_back(
            gainToDb((power[to] - power[from]) / std::max(cross[to] - cross[from], 1e-16)));
    }
    return track;
}

double medianDb(const std::vector<double> &track, std::size_t from, std::size_t to) {
    std::vector<double> part(track.begin() + static_cast<std::ptrdiff_t>(from),
                             track.begin() + static_cast<std::ptrdiff_t>(to));
    std::nth_element(part.begin(), part.begin() + static_cast<std::ptrdiff_t>(part.size() / 2),
                     part.end());
    return part[part.size() / 2];
}

// From `from` until the reduction passes `level`; NaN, which fails every comparison, if never.
double millisecondsTo(const std::vector<double> &track, std::size_t from, std::size_t skip,
                      std::size_t to, double level, bool rising) {
    for (std::size_t i = from + skip; i < to; ++i)
        if (rising ? track[i] >= level : track[i] <= level)
            return 1000.0 * static_cast<double>(i - from) / kRate;
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace

TEST_CASE("la_aa_burst_map: attack and release of the reference plugin", "[gate]") {
    std::vector<Section> sections;
    for (const double seconds : kBurstSeconds) {
        sections.push_back({dbToGain(-30.0), kLead});
        sections.push_back({dbToGain(-8.0), seconds});
        sections.push_back({dbToGain(-30.0), kTail});
    }
    std::vector<double> track;
    std::size_t start = 0;
    for (const auto &target : reference_plugin::kBursts) {
        if (target.seconds == kBurstSeconds[0]) {
            track = reductionTrack(renderPair({.peakReduction = target.peakReduction,
                                               .limit = target.limit,
                                               .line = LevelingAmpConfig{}},
                                              kRate, kToneHz, sections));
            start = 0;
        }
        const std::size_t on = start + samplesFor(kRate, kLead);
        const std::size_t off = on + samplesFor(kRate, target.seconds);
        const std::size_t next = off + samplesFor(kRate, kTail);
        start = next;
        const double rest = medianDb(track, on - 4800, on - 480);
        const double end = medianDb(
            track, off - samplesFor(kRate, std::min(0.2 * target.seconds, 0.05)) - 48, off - 48);
        const auto left = [&](double seconds) {
            const std::size_t middle = off + samplesFor(kRate, seconds);
            return medianDb(track, middle - 48, middle + 48);
        };
        const auto level = [&](double share) { return rest + share * (end - rest); };
        INFO("PEAK REDUCTION " << target.peakReduction << ", limit " << target.limit << ", burst "
                               << target.seconds << " s");
        const auto checkDb = [](const char *name, double measured, double expected) {
            INFO(name);
            CHECK_THAT(measured, WithinAbs(expected, kEnvelopeDb));
        };
        checkDb("end", end, target.endDb);
        checkDb("20 ms after", left(0.02), target.left20Db);
        checkDb("200 ms after", left(0.2), target.left200Db);
        checkDb("1000 ms after", left(1.0), target.left1000Db);
        const auto checkMs = [](const char *name, double measured, double expected) {
            INFO(name << ", ms");
            CHECK_THAT(measured, WithinRel(expected, kTimeRatio));
        };
        checkMs("attack to 63 %", millisecondsTo(track, on, 0, off, level(0.63), true),
                target.attack63Ms);
        checkMs("attack to 90 %", millisecondsTo(track, on, 0, off, level(0.9), true),
                target.attack90Ms);
        checkMs("release to 50 %", millisecondsTo(track, off, 57, next, level(0.5), false),
                target.release50Ms);
        checkMs("release to 10 %", millisecondsTo(track, off, 57, next, level(0.1), false),
                target.release10Ms);
    }
}
