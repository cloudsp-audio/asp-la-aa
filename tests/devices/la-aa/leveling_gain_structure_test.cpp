// Whole unit without gain reduction against PUBLISHED data (plan task la-aa-S3-S5-T03) and, for
// the gain, the reference plugin. Nothing here comes from our simulation, except numbers that are
// printed and marked as simulated.
//   [SVC-1]    factory specification: gain 40 +/-1 dB, THD below 0.35 % at +10 dBm and below 0.75 %
//              at +16 dBm, 600 ohm line and load.
//   [MFR-3]    output transformer: +/-2 dB from 20 Hz to 40 kHz, maximum level +15 dBm.
//   [PAPER-10] one real unit, 1 kHz, no gain reduction, GAIN not published.
#include "devices/la-aa/BehaviourMap.h"
#include "devices/la-aa/LevelingMeter.h"
#include "devices/la-aa/OutputAmplifier.h"
#include "devices/la-aa/ReferencePluginTargets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace leveling_map;
using analog::la_aa::OutputAmplifier;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kPrintedR22 = 33e3; // as printed on every drawing [SVC-2 p9]
constexpr double kOtherR22 = 68e3;   // fits the printed DC marks, open question Q4.4
constexpr double kSettleSeconds = 0.6;
constexpr double kReadingSeconds = 0.1;

std::unique_ptr<LevelingAmp> makeUnit(double r22Ohms, double gain, bool limit, double rate) {
    LevelingAmpConfig config = ratedLine();
    config.r22Ohms = r22Ohms;
    auto device = std::make_unique<LevelingAmp>(config);
    device->setParameter("peak_reduction", 0.0);
    device->setParameter("mode", limit ? 1.0 : 0.0);
    device->setParameter("gain", gain);
    device->setParameter("sidechain_hf", 0.0);
    device->prepare(rate, 512, 1);
    return device;
}

struct Reading {
    double outputDbm;
    Distortion distortion;
};

// Settled 1 kHz tone from rest.
Reading measure(LevelingAmp &device, double rate, double inputPeak) {
    device.reset();
    const std::vector<float> out =
        renderTone(device, rate, kToneHz, {{inputPeak, kSettleSeconds + kReadingSeconds}});
    return {outputDbm(tonePeak(out, out.size(), kReadingSeconds, kToneHz, rate)),
            distortionOf(out, out.size(), kReadingSeconds, kToneHz, rate)};
}

double unitGainDb(double r22Ohms, bool limit, double rate, double inputDbm) {
    const auto device = makeUnit(r22Ohms, 100.0, limit, rate);
    return measure(*device, rate, peakForDbm(inputDbm)).outputDbm - inputDbm;
}

Reading measureAtOutput(LevelingAmp &device, double rate, double wantedDbm) {
    double inputDbm = wantedDbm - 40.0;
    Reading reading = measure(device, rate, peakForDbm(inputDbm));
    for (int i = 0; i < 12 && std::abs(reading.outputDbm - wantedDbm) > 0.01; ++i) {
        inputDbm += wantedDbm - reading.outputDbm;
        reading = measure(device, rate, peakForDbm(inputDbm));
    }
    return reading;
}

// Wiper to load, for one settled sine; hz must be an integer.
double amplifierGain(const OutputAmplifier &amplifier, double rate, double hz, double wiperVolts) {
    OutputAmplifier::State state{};
    std::vector<double> out;
    const double step = 2.0 * std::numbers::pi * hz / rate;
    for (std::size_t i = 0; i < samplesFor(rate, 2.0); ++i)
        out.push_back(
            amplifier.processSample(state, wiperVolts * std::sin(step * static_cast<double>(i))));
    const std::size_t window = samplesFor(rate, 1.0);
    return analog_test::fitSine(out.data(), out.size() - window, window, hz / rate).amplitude /
           wiperVolts;
}

} // namespace

// The reference plugin gives 37.63 dB on a quiet tone; a real unit is specified at 40 +/-1 dB
// [SVC-1]. On the line of the plugin, with its default R22.
TEST_CASE("la_aa_gain_structure: gain of the reference plugin at GAIN 100", "[gate][measured]") {
    analog_test::Rng rng(20261213);
    for (const double rate : {44100.0, 96000.0, 192000.0})
        for (const bool limit : {false, true}) {
            const double inputDb = -50.0 + rng.uniform(-3.0, 3.0);
            INFO("sample rate " << rate << ", limit " << limit << ", " << inputDb << " dBFS in");
            const double peak = staircasePeaks({.limit = limit, .gain = 100.0, .line = {}}, rate,
                                               kToneHz, {dbToGain(inputDb)}, 1.0)[0];
            CHECK_THAT(gainToDb(peak) - inputDb,
                       WithinAbs(reference_plugin::kQuietFullGainDb, 1.0));
        }
}

// Recorded, not gated: a limit here would decide Q4.4 in passing. Our simulation gives 38.1 dB.
TEST_CASE("la_aa_gain_structure: gain with R22 68k", "[record]") {
    for (const bool limit : {false, true})
        std::cout << "[la_aa_gain_structure] GAIN 100, " << (limit ? "LIMIT" : "COMPRESS")
                  << ": R22 33k " << unitGainDb(kPrintedR22, limit, 96000.0, -40.0) << " dB, 68k "
                  << unitGainDb(kOtherR22, limit, 96000.0, -40.0)
                  << " dB (published 40 +/-1 dB; simulated in LIMIT 40.6 and 38.1 dB)\n";
}

TEST_CASE("la_aa_gain_structure: distortion inside the factory limits", "[gate][published]") {
    struct Limit {
        double outputDbm;
        double thdPercent;
    };
    const Limit limits[] = {{10.0, 0.35}, {16.0, 0.75}};
    for (const double rate : {48000.0, 96000.0})
        for (const double r22Ohms : {kPrintedR22, kOtherR22})
            // The published figures name no GAIN: full up, and mid-rotation, the normal setting.
            for (const double gain : {50.0, 100.0}) {
                const auto device = makeUnit(r22Ohms, gain, false, rate);
                for (const Limit &limit : limits) {
                    const Reading reading = measureAtOutput(*device, rate, limit.outputDbm);
                    INFO("sample rate " << rate << ", R22 " << r22Ohms << ", GAIN " << gain << ", "
                                        << reading.outputDbm << " dBm out");
                    CHECK_THAT(reading.outputDbm, WithinAbs(limit.outputDbm, 0.02));
                    CHECK(reading.distortion.thdPercent < limit.thdPercent);
                }
                CHECK(device->getStageResetCount() == 0u);
            }
}

TEST_CASE("la_aa_gain_structure: one real unit, distortion against input level", "[record]") {
    constexpr double rate = 48000.0;
    struct Published {
        double inputDbu;
        double thdPercent;
    };
    const Published published[] = {{0.0, 0.20}, {9.0, 0.50}, {16.0, 0.90}};
    for (const double r22Ohms : {kPrintedR22, kOtherR22}) {
        double bestGain = 0.0;
        double bestError = std::numeric_limits<double>::infinity();
        for (double gain = 20.0; gain <= 80.0; gain += 5.0) {
            const auto device = makeUnit(r22Ohms, gain, false, rate);
            double error = 0.0;
            for (const Published &point : published) {
                const double thd =
                    measure(*device, rate, peakForDbu(point.inputDbu)).distortion.thdPercent;
                error += std::pow(gainToDb((thd + 1e-9) / point.thdPercent), 2.0);
            }
            if (error < bestError) {
                bestError = error;
                bestGain = gain;
            }
        }
        std::cout << "[la_aa_gain_structure] R22 " << r22Ohms / 1000.0 << "k, best fit at GAIN "
                  << bestGain << " (rms error " << std::sqrt(bestError / 3.0) << " dB)\n"
                  << "  published THD 0.20 / 0.50 / 0.90 % at 0 / +9 / +16 dBu in;"
                     " H2 -54, H3 -85 dBc at 0 dBu\n";
        const auto device = makeUnit(r22Ohms, bestGain, false, rate);
        for (const double inputDbu : {-9.0, -6.0, -3.0, 0.0, 3.0, 6.0, 9.0, 12.0, 14.0, 16.0}) {
            const Reading reading = measure(*device, rate, peakForDbu(inputDbu));
            std::cout << "  " << inputDbu << " dBu in: " << reading.outputDbm << " dBm out, THD "
                      << reading.distortion.thdPercent << " %, H2 " << reading.distortion.dbc[2]
                      << ", H3 " << reading.distortion.dbc[3] << " dBc\n";
        }
    }
}

// The catalogue curve belongs to a 15k source; the amplifier's low impedance only makes it flatter.
// 40 kHz is not checked: the transformer's treble loss is not modeled.
TEST_CASE("la_aa_gain_structure: 20 Hz at the transformer's maximum level", "[gate][published]") {
    for (const double rate : {44100.0, 96000.0, 192000.0}) {
        const auto amplifier = std::make_unique<OutputAmplifier>();
        REQUIRE(amplifier->prepare(kPrintedR22, rate, kRatedLoadOhms));
        const double loadVolts = peakForDbu(15.0) * kFullScaleVolts; // 0 dBm is 0 dBu at 600 ohm
        const double wiperVolts = loadVolts / amplifierGain(*amplifier, rate, 1000.0, 0.01);
        const double middle = amplifierGain(*amplifier, rate, 1000.0, wiperVolts);
        const double levelDbm = outputDbm(middle * wiperVolts / kFullScaleVolts);
        const double differenceDb =
            gainToDb(amplifierGain(*amplifier, rate, 20.0, wiperVolts) / middle);
        INFO("sample rate " << rate << ", " << levelDbm << " dBm: 20 Hz against 1 kHz "
                            << differenceDb << " dB");
        CHECK_THAT(levelDbm, WithinAbs(15.0, 0.1));
        CHECK_THAT(differenceDb, WithinAbs(0.0, 2.0));
    }
}

TEST_CASE("la_aa_gain_structure: bass lift and output impedance", "[record]") {
    // The catalogue curve of T2 [MFR-3] is drawn for a 15k source, so it shows the loss that the
    // low source impedance turns into this lift. The manual says about 150 ohm [SVC-2 p3].
    constexpr double rate = 96000.0;
    const auto amplifier = std::make_unique<OutputAmplifier>();
    REQUIRE(amplifier->prepare(kPrintedR22, rate, kRatedLoadOhms));
    const auto gainAt = [&](double hz) { return amplifierGain(*amplifier, rate, hz, 0.01); };
    const double middle = gainAt(1000.0);
    std::cout << "[la_aa_gain_structure] C5 with T2, dB re 1 kHz: 10 Hz "
              << gainToDb(gainAt(10.0) / middle) << ", 20 Hz " << gainToDb(gainAt(20.0) / middle)
              << ", 40 Hz " << gainToDb(gainAt(40.0) / middle) << "\n";

    // The load is fixed, so the impedance is calculated from the idle point. T2 5.5:1, 1430 ohm
    // primary, 57 ohm secondary (assumed), 600 ohm load.
    constexpr double turnsSquared = 5.5 * 5.5;
    constexpr double reflectedOhms = turnsSquared * 657.0;
    const double nodeGain = middle * 5.5 * 657.0 / 600.0 * (1430.0 + reflectedOhms) / reflectedOhms;
    const double feedback = amplifier->curve().at(0.0).slope / nodeGain;
    const double nodeOhms = amplifier->curve().smallSignal().outputOhms / feedback;
    std::cout << "[la_aa_gain_structure] output impedance "
              << (nodeOhms + 1430.0) / turnsSquared + 57.0
              << " ohm (published about 150; simulated 106)\n";
}

TEST_CASE("la_aa_gain_structure: R22 is a checked build setting", "[gate]") {
    CHECK(LevelingAmpConfig{}.r22Ohms == kPrintedR22);
    const auto build = [](double r22Ohms) {
        LevelingAmpConfig config;
        config.r22Ohms = r22Ohms;
        return std::make_unique<LevelingAmp>(config);
    };
    CHECK_NOTHROW(build(20e3));
    CHECK_NOTHROW(build(100e3));
    for (const double r22Ohms : {0.0, 19999.0, 100001.0, std::numeric_limits<double>::infinity(),
                                 std::numeric_limits<double>::quiet_NaN()}) {
        INFO("R22 " << r22Ohms);
        CHECK_THROWS_AS(build(r22Ohms), std::invalid_argument);
    }
}
