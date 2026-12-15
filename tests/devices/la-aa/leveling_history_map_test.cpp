// TREND checks on the cell's memory, conditions B6 and B9 (plan task la-aa-S1-S2-T13). The data
// come from a DIY cell behind a similar driver [PAPER-13], not from the unit's own cell, so only
// the order is checked. The published numbers are in the comments and in la_aa_pass2_curves.
#include "devices/la-aa/BehaviourMap.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <vector>

using namespace leveling_map;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kRate = 48000.0;

} // namespace

TEST_CASE("la_aa_history_map: B6, a second burst attacks sooner and ends deeper", "[trend]") {
    const double dial = burstPairDial(kRate);
    for (const double pause : {1.0, 0.25}) {
        const TonePair bursts = runBurstPair(kRate, dial, pause);
        const std::vector<double> envelope = envelopeDb(bursts, kRate, kToneHz, kWindowSeconds);
        constexpr double firstEnd = kPairLead + kPairBurst;
        const double secondStart = firstEnd + pause;
        const double firstReduction = envelopeAt(envelope, firstEnd - 0.01);
        const double secondReduction = envelopeAt(envelope, secondStart + kPairBurst - 0.01);
        // Published: 0.48 s from rest, 0.06 s after a pause of 1 s.
        const double firstSeconds = attackSeconds(bursts, kRate, kPairLead, kPairBurst, 3.5);
        const double secondSeconds = attackSeconds(bursts, kRate, secondStart, kPairBurst, 3.5);
        INFO("PEAK REDUCTION " << dial << ", pause " << pause << " s: 3.5 dB after " << firstSeconds
                               << " s, then " << secondSeconds << " s; " << firstReduction
                               << " dB at the end, then " << secondReduction);
        CHECK(envelopeAt(envelope, kPairLead - 0.01) < 0.05);
        REQUIRE_THAT(firstReduction, WithinAbs(6.0, 0.1));
        // Otherwise the second burst starts beyond the level it is timed to.
        CHECK(envelopeAt(envelope, secondStart - 0.01) < 3.5);
        CHECK(secondSeconds < firstSeconds);
        CHECK(secondReduction > firstReduction);
    }
}

TEST_CASE("la_aa_history_map: B9, recovery takes longer after a longer burst", "[trend]") {
    const double dial = deepBurstDial(kRate);
    const auto secondsTo4Db = [&](double burstSeconds) {
        const std::vector<double> envelope = runDeepBurst(kRate, dial, burstSeconds);
        const double burstEnd = kDeepLead + burstSeconds;
        const double reduction = envelopeAt(envelope, burstEnd - 0.01);
        INFO("PEAK REDUCTION " << dial << ", burst " << burstSeconds << " s: " << reduction
                               << " dB at its end");
        CHECK(envelopeAt(envelope, kDeepLead - 0.01) < 0.05);
        REQUIRE(reduction > 4.0);
        if (burstSeconds == 5.0)
            REQUIRE_THAT(reduction, WithinAbs(23.0, 0.1));
        // It has to get there before the recording ends.
        REQUIRE(envelope.back() < 4.0);
        return secondsUntil(envelope, burstEnd, 4.0, false);
    };
    // Published: 1.6 / 1.2 / 0.15 s.
    const double after5 = secondsTo4Db(5.0);
    const double after1 = secondsTo4Db(1.0);
    const double after03 = secondsTo4Db(0.3);
    INFO("4 dB left after " << after5 << " / " << after1 << " / " << after03
                            << " s for bursts of 5 / 1 / 0.3 s");
    CHECK(after5 > after1);
    CHECK(after1 > after03);
}
