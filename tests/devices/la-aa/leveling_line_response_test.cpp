// The whole unit without compression, as the plugin runs it by default: a modern line in front and
// behind, 2x oversampling (plan task la-aa-S1-S5-T18). Both references are recordings of real units
// [DATA-1, DATA-2], measured against a loopback of the same interface.
//
// The line conditions, C4 and the GAIN taper were fitted to these numbers. So this test shows that
// the device reaches them and keeps them at every sample rate, not that they hold for a third unit.
#include "devices/la-aa/LevelingAmpParameters.h"
#include "devices/la-aa/LevelingMeter.h"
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

// Against the middle of the two units. They lie up to 0.46 dB apart (20 kHz), so one unit is at
// most 0.23 dB from the middle: no tighter limit can be defended. dsp-metrics allows 0.5 dB and
// aims at 0.2 dB.
constexpr double kResponseDb = 0.3;
constexpr double kResponseTargetDb = 0.2;
// dsp-metrics "Control laws". The reading itself repeats within 0.02 dB.
constexpr double kGainDb = 0.5;

struct ResponsePoint {
    double hz;
    double firstUnitDb;
    double secondUnitDb;
};
// dB against 1 kHz.
constexpr ResponsePoint kUnits[] = {
    {20.0, -0.41, -0.16},  {30.0, -0.20, -0.07},  {50.0, -0.13, -0.06},  {100.0, -0.06, -0.04},
    {4000.0, 0.06, 0.04},  {6000.0, 0.13, 0.09},  {8000.0, 0.23, 0.17},  {10000.0, 0.33, 0.27},
    {12000.0, 0.43, 0.37}, {15000.0, 0.59, 0.64}, {18000.0, 0.69, 0.95}, {20000.0, 0.69, 1.15}};

constexpr double kMeasuredDial = 23.0;
constexpr double kCompressDb = -3.39;
constexpr double kLimitDb = -3.46;

double gainDb(double hostRate, double hz, double gain, bool limit) {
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
    std::vector<float> samples = analog_test::sine(hostRate, count, hz, kPeak);
    for (std::size_t done = 0; done < count; done += 512) {
        float *channel = samples.data() + done;
        device.process(&channel, 1, static_cast<int>(std::min<std::size_t>(512, count - done)));
    }
    return gainToDb(leveling_meter::tonePeak(samples, count, kReadingSeconds, hz, hostRate) /
                    kPeak);
}

} // namespace

TEST_CASE("la_aa_line_response: between two real units, 20 Hz to 20 kHz", "[gate][measured]") {
    for (const double rate : kHostRates) {
        const double middle = gainDb(rate, 1000.0, kMeasuredDial, false);
        int targetMissed = 0;
        for (const ResponsePoint &point : kUnits) {
            const double measured = gainDb(rate, point.hz, kMeasuredDial, false) - middle;
            const double expected = 0.5 * (point.firstUnitDb + point.secondUnitDb);
            INFO("sample rate " << rate << ", " << point.hz << " Hz: " << measured
                                << " dB, the units " << point.firstUnitDb << " and "
                                << point.secondUnitDb << " dB");
            CHECK_THAT(measured, WithinAbs(expected, kResponseDb));
            targetMissed += std::abs(measured - expected) > kResponseTargetDb ? 1 : 0;
            std::cout << "[la_aa_line_response] " << rate << " Hz, " << point.hz
                      << " Hz: " << measured << " dB, middle of the units " << expected << " dB\n";
        }
        if (targetMissed > 0)
            WARN(targetMissed << " points miss the 0.2 dB target at sample rate " << rate);
    }
}

TEST_CASE("la_aa_line_response: GAIN 23 gives the level of a real unit", "[gate][measured]") {
    for (const double rate : kHostRates) {
        const double compress = gainDb(rate, 1000.0, kMeasuredDial, false);
        const double limit = gainDb(rate, 1000.0, kMeasuredDial, true);
        std::cout << "[la_aa_line_response] " << rate << " Hz, GAIN 23: COMPRESS " << compress
                  << " dB, LIMIT " << limit << " dB\n";
        INFO("sample rate " << rate);
        CHECK_THAT(compress, WithinAbs(kCompressDb, kGainDb));
        CHECK_THAT(limit, WithinAbs(kLimitDb, kGainDb));
    }
}
