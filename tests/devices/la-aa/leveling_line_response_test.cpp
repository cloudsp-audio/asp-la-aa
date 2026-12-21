// The whole unit without compression, as the plugin runs it by default: a modern line in front and
// behind, 2x oversampling (plan task la-aa-S1-S5-T18), against the reference plugin.
#include "devices/la-aa/LevelingAmpParameters.h"
#include "devices/la-aa/LevelingMeter.h"
#include "devices/la-aa/ReferencePluginTargets.h"
#include "dsp/oversampling/OversampledDevice.h"
#include "dsp/oversampling/OversamplingFactor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <string_view>
#include <vector>

using analog::shared::OversampledDevice;
using analog::shared::OversamplingFactor;
using analog_test::gainToDb;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kHostRates[] = {44100.0, 48000.0, 96000.0};
constexpr double kSettleSeconds = 1.5; // C5 with T2 rings at a few Hz
constexpr double kReadingSeconds = 0.5;
constexpr double kPeak = 0.05;

// dsp-metrics allows 0.5 dB and aims at 0.2 dB; 0.3 dB is the limit this test has always had.
constexpr double kResponseDb = 0.3;
constexpr double kResponseTargetDb = 0.2;
// dsp-metrics "Control laws". The reading itself repeats within 0.02 dB.
constexpr double kGainDb = 0.5;

constexpr double kMeasuredDial = 30.0;

double gainDb(double hostRate, double hz, double gain, bool limit, double peak = kPeak) {
    std::vector<std::string_view> ids;
    for (const auto &info : analog::la_aa::parameterInfo)
        ids.push_back(info.id);
    OversampledDevice device([] { return std::make_unique<analog::la_aa::LevelingAmp>(); }, ids);
    device.setParameter("peak_reduction", 0.0);
    device.setParameter("gain", gain);
    device.setParameter("mode", limit ? 1.0 : 0.0);
    device.setTarget(static_cast<OversamplingFactor>(2), 0, analog::shared::SwitchKind::Immediate);
    device.prepare(hostRate, 512, 1);

    const std::size_t count = analog_test::samplesFor(hostRate, kSettleSeconds + kReadingSeconds);
    std::vector<float> samples = analog_test::sine(hostRate, count, hz, peak);
    for (std::size_t done = 0; done < count; done += 512) {
        float *channel = samples.data() + done;
        device.process(&channel, 1, static_cast<int>(std::min<std::size_t>(512, count - done)));
    }
    return gainToDb(leveling_meter::tonePeak(samples, count, kReadingSeconds, hz, hostRate) / peak);
}

} // namespace

TEST_CASE("la_aa_line_response: the reference plugin, 20 Hz to 20 kHz", "[gate][measured]") {
    for (const double rate : kHostRates) {
        const double middle = gainDb(rate, 1000.0, kMeasuredDial, false);
        int targetMissed = 0;
        for (const auto &point : reference_plugin::kResponse) {
            const double measured = gainDb(rate, point.hz, kMeasuredDial, false) - middle;
            INFO("sample rate " << rate << ", " << point.hz << " Hz");
            CHECK_THAT(measured, WithinAbs(point.db, kResponseDb));
            targetMissed += std::abs(measured - point.db) > kResponseTargetDb ? 1 : 0;
            std::cout << "[la_aa_line_response] " << rate << " Hz, " << point.hz
                      << " Hz: " << measured << " dB, reference " << point.db << " dB\n";
        }
        if (targetMissed > 0)
            WARN(targetMissed << " points miss the 0.2 dB target at sample rate " << rate);
    }
}

TEST_CASE("la_aa_line_response: GAIN gives the level of the reference plugin", "[gate][measured]") {
    for (const double rate : kHostRates)
        for (const auto &target : reference_plugin::kGain)
            for (const bool limit : {false, true}) {
                const double measured = gainDb(rate, 1000.0, target.dial, limit,
                                               leveling_meter::dbToGain(target.inputDb));
                INFO("sample rate " << rate << ", GAIN " << target.dial << ", limit " << limit);
                CHECK_THAT(measured, WithinAbs(target.db, kGainDb));
            }
}
