// Static behavior (plan task la-aa-S1-S2-T13): a gate on the static curves of the
// reference plugin and a trend on the local ratio of a measured reissue unit.
#include "devices/la-aa/BehaviourMap.h"
#include "devices/la-aa/ReferencePluginTargets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <vector>

using namespace leveling_map;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kRate = 48000.0;

} // namespace

// The same staircase as the measurement: 0.8 s per step of 2 dB from -46 dBFS, read over 0.2 s.
// dsp-metrics "Static transfer curve": +/-0.5 dB (target 0.2 dB).
TEST_CASE("la_aa_ratio_map: static curves of the reference plugin", "[gate]") {
    const std::vector<double> inputDb = levelRange(-46.0, 0.0, 2.0);
    std::vector<double> peaks;
    for (const double level : inputDb)
        peaks.push_back(dbToGain(level));
    int targetMissed = 0;
    std::vector<double> reduction;
    const reference_plugin::StaticTarget *previous = nullptr;
    for (const auto &target : reference_plugin::kStatic) {
        if (previous == nullptr || previous->peakReduction != target.peakReduction ||
            previous->limit != target.limit)
            reduction = staircaseReductionDb({.peakReduction = target.peakReduction,
                                              .limit = target.limit,
                                              .line = LevelingAmpConfig{}},
                                             kRate, kToneHz, peaks, 0.8);
        previous = &target;
        const double measured =
            reduction[static_cast<std::size_t>(std::lround((target.inputDb + 46.0) / 2.0))];
        INFO("PEAK REDUCTION " << target.peakReduction << ", limit " << target.limit << ", "
                               << target.inputDb << " dBFS");
        CHECK_THAT(measured, WithinAbs(target.reductionDb, 0.5));
        targetMissed += std::abs(measured - target.reductionDb) > 0.2 ? 1 : 0;
    }
    if (targetMissed > 0)
        WARN(targetMissed << " of " << std::size(reference_plugin::kStatic)
                          << " points miss the 0.2 dB target");
}

TEST_CASE("la_aa_ratio_map: in COMPRESS the local ratio rises to a peak, then falls", "[trend]") {
    // [MFR-UA04 Fig 7] at 1842 Hz, in steps of 4 dB: 2.1 : 1 at 1 dB of reduction, 5.7 : 1 at 10 to
    // 13 dB, 3.1 : 1 at 28 dB. Knob and switch are not stated, so only the shape is checked,
    // between 1 and 28 dB of reduction.
    const std::vector<RatioPoint> all =
        localSlopes({.peakReduction = kFactoryDial}, kRate, 1842.0, levelRange(-40.0, 16.0, 4.0));
    std::vector<RatioPoint> points;
    std::copy_if(all.begin(), all.end(), std::back_inserter(points), [](const RatioPoint &point) {
        return point.reductionDb >= 1.0 && point.reductionDb <= 30.0;
    });
    REQUIRE(points.size() >= 5);
    REQUIRE(points.back().reductionDb >= 20.0);
    // The highest ratio is the flattest output.
    const auto peak =
        std::min_element(points.begin(), points.end(), [](const auto &a, const auto &b) {
            return a.outputSlope < b.outputSlope;
        });
    for (const RatioPoint &point : points)
        UNSCOPED_INFO(point.reductionDb << " dB: " << 1.0 / point.outputSlope << " : 1");
    INFO("highest ratio at " << peak->reductionDb << " dB");
    CHECK(peak != points.begin());
    CHECK(peak != points.end() - 1);
}
