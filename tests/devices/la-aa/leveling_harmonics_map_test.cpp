// Distortion with and without gain reduction against the reference plugin (plan tasks
// la-aa-S1-S2-T11 and T13). Harmonics are settled levels relative to the fundamental at the output.
//
// 96 kHz is what the plugin runs at with its default 2x oversampling.
#include "devices/la-aa/BehaviourMap.h"
#include "devices/la-aa/ReferencePluginTargets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cstddef>
#include <vector>

using namespace leveling_map;
using Catch::Matchers::WithinAbs;

// dsp-metrics "Harmonics": +/-2 dB above -80 dBc, and above -100 dBc in both or in neither.
TEST_CASE("la_aa_harmonics_map: H2, H3, H5 and THD of the reference plugin", "[gate]") {
    constexpr double rate = 96000.0;
    constexpr std::size_t orders[] = {2, 3, 5};
    for (const auto &target : reference_plugin::kHarmonics) {
        const auto device =
            makeDevice({.peakReduction = target.peakReduction, .line = LevelingAmpConfig{}}, rate);
        const std::vector<float> out =
            renderTone(*device, rate, target.hz, {{dbToGain(target.inputDb), 3.0}});
        const Distortion measured = distortionOf(out, out.size(), 0.5, target.hz, rate);
        INFO("PEAK REDUCTION " << target.peakReduction << ", " << target.hz << " Hz, "
                               << target.inputDb << " dBFS");
        {
            INFO("THD " << measured.thdPercent << " %, expected " << target.thdPercent << " %");
            CHECK_THAT(gainToDb(measured.thdPercent / target.thdPercent), WithinAbs(0.0, 2.0));
        }
        for (std::size_t i = 0; i < 3; ++i) {
            const double dbc = measured.dbc[orders[i]];
            INFO("H" << orders[i] << " " << dbc << " dBc, expected " << target.dbc[i]);
            if (target.dbc[i] > -80.0)
                CHECK_THAT(dbc, WithinAbs(target.dbc[i], 2.0));
            else
                CHECK((dbc > -100.0) == (target.dbc[i] > -100.0));
        }
    }
}
