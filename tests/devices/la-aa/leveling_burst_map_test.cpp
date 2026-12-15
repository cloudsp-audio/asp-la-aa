// Gate on the time behavior of one real unit, condition B1 (plan task la-aa-S1-S2-T13).
// Gain reduction at fixed times, never one percentage: the release is not exponential, so a single
// time says little about its shape.
//
// Limit: dsp-metrics "Envelope error", +/-0.5 dB (target 0.2 dB). The source's own reading error
// (+/-0.1 dB, 28 ms per pixel) is inside it and not added. The dsp-metrics +/-10 % on time
// constants is not used: one pixel is 25 % of the published attack.
#include "devices/la-aa/BehaviourMap.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <span>

using namespace leveling_map;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kRate = 48000.0;
constexpr double kEnvelopeDb = 0.5;
constexpr double kEnvelopeTargetDb = 0.2;

void checkPoints(const BurstRun &run, std::span<const TimePoint> points, double edgeSeconds,
                 const char *part) {
    int targetMissed = 0;
    for (const TimePoint &point : points) {
        const double reduction = envelopeAt(run.envelope, edgeSeconds + point.seconds);
        INFO(part << " " << point.seconds << " s after the edge");
        CHECK_THAT(reduction, WithinAbs(point.reductionDb, kEnvelopeDb));
        targetMissed += std::abs(reduction - point.reductionDb) > kEnvelopeTargetDb ? 1 : 0;
    }
    if (targetMissed > 0)
        WARN(part << ": " << targetMissed << " of " << points.size()
                  << " points miss the 0.2 dB target");
}

} // namespace

TEST_CASE("la_aa_burst_map: B1, one real unit at 0 / +12 / 0 dBu", "[gate]") {
    const BurstRun run = runRealUnitBurst(kRate);
    constexpr double burstStart = kRealUnitLead;
    constexpr double burstEnd = kRealUnitLead + kRealUnitBurst;
    const double before = envelopeAt(run.envelope, burstStart - 0.01);
    INFO("PEAK REDUCTION " << run.dial << ", " << before << " dB before the burst");
    REQUIRE_THAT(envelopeAt(run.envelope, burstEnd - 0.01), WithinAbs(kRealUnitReductionDb, 0.05));
    // 0 dBu sits just under threshold: under 0.03 dB published, plus 0.1 dB of reading error.
    CHECK(before <= 0.13);
    checkPoints(run, kRealUnitAttack, burstStart, "attack");
    checkPoints(run, kRealUnitRelease, burstEnd, "release");
}
