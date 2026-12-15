// Distortion of the cell in gain reduction, conditions B3, B4 and B5 (plan tasks la-aa-S1-S2-T11
// and T13). Harmonics are settled levels relative to the fundamental at the output.
//
// 96 kHz: the odd series falls by about 18 dB per octave, so what folds back onto H15 of 1 kHz
// comes from H81 and lies more than 40 dB below it [calc from the published series].
#include "devices/la-aa/BehaviourMap.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cstddef>
#include <vector>

using namespace leveling_map;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kRate = 96000.0;

} // namespace

TEST_CASE("la_aa_harmonics_map: B5, odd series of one real unit at +12 dBu", "[gate]") {
    const double dial = realUnitDial(kRate);
    const auto device = makeDevice({.peakReduction = dial}, kRate);
    const std::vector<float> out =
        renderTone(*device, kRate, kToneHz,
                   {{peakForDbu(0.0), kRealUnitLead}, {peakForDbu(12.0), kRealUnitBurst}});
    const Distortion measured = distortionOf(out, out.size(), 0.5, kToneHz, kRate);
    INFO("PEAK REDUCTION " << dial << ", THD " << measured.thdPercent << " % (published 2.64 %)");
    for (const Harmonic &harmonic : kRealUnitOddSeries) {
        if (harmonic.order > 15)
            continue;
        INFO("H" << harmonic.order);
        // dsp-metrics "Harmonics": +/-2 dB above -80 dBc. The reading error of +/-1 dB is inside it
        // and not added.
        CHECK_THAT(measured.dbc[static_cast<std::size_t>(harmonic.order)],
                   WithinAbs(harmonic.dbc, 2.0));
    }
}

TEST_CASE("la_aa_harmonics_map: B3 and B4, THD at +4 dBu and 6 dB of reduction", "[gate][trend]") {
    std::vector<double> thd;
    for (const double hz : kSixUnitHz) {
        thd.push_back(
            distortionAtReduction(kRate, hz, kSixUnitDbu, kSixUnitReductionDb).thdPercent);
        UNSCOPED_INFO(hz << " Hz: " << thd.back() << " %");
    }
    const double at63 = thd[0];
    const double at250 = thd[2];
    const double at500 = thd[3];
    const double at1000 = thd[4];
    INFO("THD at 63 / 250 / 500 / 1000 Hz: " << at63 << " / " << at250 << " / " << at500 << " / "
                                             << at1000 << " %");
    // B3, gate: the range of six units [PAPER-12] in place of dsp-metrics +/-2 dB, because the
    // units differ from each other by 13 dB.
    CHECK(at1000 >= 0.94);
    CHECK(at1000 <= 4.22);
    // B4, trend. "Flat" is the largest spread of any of the six units from 250 Hz to 1 kHz,
    // 0.75 to 0.94 %. At 63 Hz four of the six lie above their 250 Hz value.
    CHECK(std::max({at250, at500, at1000}) <= 0.94 / 0.75 * std::min({at250, at500, at1000}));
    CHECK(at63 >= at250);
}
