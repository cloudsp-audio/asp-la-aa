// Static behavior (plan task la-aa-S1-S2-T13): a gate on the factory limiter curve and a trend on
// the local ratio of a measured reissue unit. The sources disagree at deep reduction; they are
// checked separately and never averaged.
#include "devices/la-aa/BehaviourMap.h"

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

TEST_CASE("la_aa_ratio_map: factory limiter curve, LIMIT", "[gate]") {
    // dsp-metrics "Static transfer curve": +/-0.5 dB (target 0.2 dB). The curve's reading error of
    // +/-0.3 dB is inside it and not added. Its frequency is not stated (1 kHz used) and its PEAK
    // REDUCTION is assumed fully up.
    std::vector<double> inputDbm;
    for (const LevelPoint &point : kFactoryLimiter)
        inputDbm.push_back(point.inputDbm);
    const std::vector<double> reduction = staircaseReductionDb(
        {.peakReduction = kFactoryDial, .limit = true}, kRate, kToneHz, peaksForDbm(inputDbm), 6.0);
    int targetMissed = 0;
    for (std::size_t i = 0; i < inputDbm.size(); ++i) {
        const double outputDbm = inputDbm[i] + 30.0 - reduction[i];
        INFO(inputDbm[i] << " dBm in, " << reduction[i] << " dB of reduction");
        CHECK_THAT(outputDbm, WithinAbs(kFactoryLimiter[i].outputDbm, 0.5));
        targetMissed += std::abs(outputDbm - kFactoryLimiter[i].outputDbm) > 0.2 ? 1 : 0;
    }
    if (targetMissed > 0)
        WARN(targetMissed << " of " << inputDbm.size() << " points miss the 0.2 dB target");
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
