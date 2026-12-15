// Plan la-aa-S1-S2-T03, harness device_robustness on LevelingAmp.
#include "common/DeviceHarness.h"
#include "devices/la-aa/LevelingAmp.h"
#include "devices/la-aa/LevelingAmpParameters.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <limits>
#include <memory>
#include <string_view>
#include <type_traits>

using analog::la_aa::LevelingAmp;
using analog::la_aa::LevelingAmpConfig;

static_assert(std::is_base_of_v<analog::DeviceProcessor, LevelingAmp>);
static_assert(std::is_final_v<LevelingAmp>);
static_assert(std::is_default_constructible_v<LevelingAmp>);
static_assert(!std::is_convertible_v<LevelingAmpConfig, LevelingAmp>,
              "constructor must be explicit");

namespace {

constexpr double compressingPeakReduction = 40.0;
constexpr double compressingGain = 50.0;

analog_test::DeviceUnderTest levelingAmpUnderTest() {
    analog_test::DeviceUnderTest dut;
    // The initial PEAK REDUCTION of 0 does not compress. These are the settings this test used
    // before the initial values changed: the cell works, so its memory and recovery are tested.
    dut.make = [] {
        auto device = std::make_unique<LevelingAmp>();
        device->setParameter("peak_reduction", compressingPeakReduction);
        device->setParameter("gain", compressingGain);
        return device;
    };
    dut.numChannels = 2;
    dut.channelsSymmetric = true;
    // spec §4 P5, on by default. la_aa_stereo_link covers the separate channels.
    dut.channelsLinked = true;
    // The spec's noise floor is 75 dB below +10 dBm, about -84 dBFS (spec §5). This limit is 36 dB
    // lower, the -120 dB that getTailSamples() is defined by. The test la_aa_loop checks that a
    // rested device gives exact zeros.
    dut.silenceMaxAbs = 1.0e-6f;
    // spec §4 S2 "Release": half of the reduction is gone in under 1 s and 20 to 30 dB clears in
    // 5 to 10 s [SVC-3 p13]. Half within 10 s is a wide limit.
    dut.programMemory = true;
    dut.recoverySeconds = 10.0;
    return dut;
}

} // namespace

TEST_CASE("device_robustness: la-aa, compressing settings", "[device_robustness]") {
    analog_test::runDeviceRobustness(levelingAmpUnderTest());
}

TEST_CASE("device_robustness: la-aa reports latency, tail and settling time",
          "[device_robustness]") {
    for (const double rate : {44100.0, 192000.0}) {
        INFO("sample rate " << rate);
        LevelingAmp device;
        device.prepare(rate, 512, 2);
        CHECK(device.getLatencySamples() == 0);
        // 120 dB decay of the slowest part of the audio path [calc]: 0.65 s for the 3.4 Hz
        // high-pass of the temporary makeup, about 1.4 s for C5 with T2 in the amplifier that
        // replaces it.
        CHECK(device.getTailSamples() >= static_cast<int>(0.6 * rate));
        CHECK(device.getTailSamples() <= static_cast<int>(2.0 * rate));
        // 120 dB decay of the cell's slowest mode at rest: about 39 s with the constants of plan
        // task la-aa-S1-S2-T14 [calc].
        CHECK(device.getSettleSamples() >= static_cast<int>(10.0 * rate));
        CHECK(device.getSettleSamples() <= static_cast<int>(400.0 * rate));
        CHECK(device.getStageResetCount() == 0u);
    }
}

TEST_CASE("device_robustness: la-aa parameter table and rejected ids", "[device_robustness]") {
    struct Expected {
        std::string_view id;
        double minimum, maximum, defaultValue;
    };
    // spec §3 "Parameter IDs" (proposed), the four of this stage, with the initial values of plan
    // task la-aa-S3-S4-T21.
    const Expected expected[] = {{"peak_reduction", 0.0, 100.0, 0.0},
                                 {"gain", 0.0, 100.0, 28.0},
                                 {"mode", 0.0, 1.0, 0.0},
                                 {"sidechain_hf", 0.0, 10.0, 0.0}};
    const analog_test::DeviceUnderTest dut = levelingAmpUnderTest();
    const analog_test::Buffer input = analog_test::programSignal(48000.0, 2, 7);
    const analog_test::BlockSchedule schedule =
        analog_test::fixedSchedule(analog_test::lengthOf(input), 64);
    const auto renderWith = [&](std::string_view id, double value) {
        const auto device = dut.make();
        CHECK(device->setParameter(id, value));
        device->prepare(48000.0, dut.maxBlockSize, 2);
        return analog_test::render(*device, input, schedule);
    };
    for (const Expected &parameter : expected) {
        INFO(parameter.id);
        const auto &table = analog::la_aa::parameterInfo;
        CHECK(std::any_of(table.begin(), table.end(), [&](const auto &info) {
            return info.id == parameter.id && info.minimum == parameter.minimum &&
                   info.maximum == parameter.maximum && info.defaultValue == parameter.defaultValue;
        }));
        INFO("values outside the range are clamped");
        CHECK(analog_test::bitIdentical(renderWith(parameter.id, 1e9),
                                        renderWith(parameter.id, parameter.maximum)));
        CHECK(analog_test::bitIdentical(renderWith(parameter.id, -1e9),
                                        renderWith(parameter.id, parameter.minimum)));
    }

    const auto device = analog_test::makePrepared(dut, 48000.0, 2);
    for (const std::string_view id : {"", "x_bypass", "x_mix", "peak_reduction ", "power", "Gain"})
        for (const double value : {0.0, 1.0, 1e9, std::numeric_limits<double>::quiet_NaN()}) {
            INFO("id '" << id << "' value " << value);
            CHECK_FALSE(device->setParameter(id, value));
        }
    const analog_test::Buffer afterAttempts = analog_test::render(*device, input, schedule);
    const analog_test::Buffer fresh =
        analog_test::render(*analog_test::makePrepared(dut, 48000.0, 2), input, schedule);
    INFO("rejected setParameter calls must not change the output");
    CHECK(analog_test::bitIdentical(fresh, afterAttempts));
}
