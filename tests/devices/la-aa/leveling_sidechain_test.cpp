// SANITY bands for the first build (plan task la-aa-S1-S2-T02), not accuracy thresholds.
//
// Expected values come from the independent circuit simulation of the 1965/66 side-chain
// [SIM-1] (spec §4 P1 "Rev 4 side-chain numbers"): input at the PEAK REDUCTION wiper, output at
// the light panel. The same script with only the four refitted parts changed (C6, R30, R8
// and the panel; R3 fully up, as here), see side_refit.py in the simulation folder. The parts were
// fitted to the reference plugin; whether they match it is checked by la_aa_ratio_map and
// la_aa_burst_map.
#include "common/SpectrumAnalysis.h"
#include "devices/la-aa/SideChainDrive.h"
#include "signals/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

using analog::la_aa::SideChainDrive;
using analog_test::gainToDb;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kFlat = 0.0;
constexpr double kMaximumR37 = 1e6;
// Low enough for the output tube to stay linear.
constexpr double kSmallVolts = 1e-3;

struct Point {
    double hz;
    double db;
};

std::vector<double> panelVolts(double rate, double hz, double wiperPeak, double r37Ohms) {
    SideChainDrive drive;
    drive.prepare(rate);
    drive.setHfSidechainOhms(r37Ohms);
    SideChainDrive::State state{};
    std::vector<double> volts;
    const double step = 2.0 * std::numbers::pi * hz / rate;
    const std::size_t count = analog_test::samplesFor(rate, 0.6);
    for (std::size_t i = 0; i < count; ++i)
        volts.push_back(
            drive.processSample(state, wiperPeak * std::sin(step * static_cast<double>(i))));
    return volts;
}

double smallSignalGainDb(double hz, double r37Ohms) {
    constexpr double rate = 192000.0;
    const std::vector<double> volts = panelVolts(rate, hz, kSmallVolts, r37Ohms);
    const std::size_t half = volts.size() / 2;
    const double peak = analog_test::fitSine(volts.data(), half, half, hz / rate).amplitude;
    return gainToDb(peak / kSmallVolts);
}

double panelRms(double wiperPeak) {
    const std::vector<double> volts = panelVolts(96000.0, 1000.0, wiperPeak, kFlat);
    const std::size_t from = volts.size() / 2;
    double sum = 0.0;
    for (std::size_t i = from; i < volts.size(); ++i)
        sum += volts[i] * volts[i];
    return std::sqrt(sum / static_cast<double>(volts.size() - from));
}

} // namespace

TEST_CASE("la_aa_sidechain: total gain and shape with R37 flat", "[sanity]") {
    const double at1k = smallSignalGainDb(1000.0, kFlat);
    CHECK_THAT(at1k, WithinAbs(57.8, 1.5));
    const Point points[] = {{30.0, 2.3},   {100.0, 4.7},   {500.0, 1.3},
                            {5000.0, 0.1}, {10000.0, 0.0}, {20000.0, -2.6}};
    for (const Point &point : points) {
        INFO(point.hz << " Hz");
        CHECK_THAT(smallSignalGainDb(point.hz, kFlat) - at1k, WithinAbs(point.db, 1.0));
    }
}

TEST_CASE("la_aa_sidechain: R37 at maximum dips near 200 Hz and lifts the treble", "[sanity]") {
    const double at1k = smallSignalGainDb(1000.0, kMaximumR37);
    // The simulation loses 5.0 dB at 1 kHz when R37 goes from 0 to 1 Mohm.
    CHECK_THAT(at1k - smallSignalGainDb(1000.0, kFlat), WithinAbs(-5.0, 1.5));
    const Point points[] = {{30.0, 1.4},   {100.0, -1.0}, {200.0, -3.2},
                            {500.0, -2.6}, {2000.0, 2.5}, {5000.0, 4.3}};
    for (const Point &point : points) {
        INFO(point.hz << " Hz");
        CHECK_THAT(smallSignalGainDb(point.hz, kMaximumR37) - at1k, WithinAbs(point.db, 1.2));
    }
}

TEST_CASE("la_aa_sidechain: panel voltage against level has a ceiling", "[sanity]") {
    struct Row {
        double wiperPeak;
        double rms;
    };
    const Row rows[] = {{0.05, 26.0}, {0.1, 46.2}, {0.2, 72.6}, {0.4, 95.9}, {0.8, 105.8}};
    for (const Row &row : rows) {
        INFO(row.wiperPeak << " V peak at the wiper");
        CHECK_THAT(panelRms(row.wiperPeak), WithinRel(row.rms, 0.15));
    }
    // More drive, up to far beyond anything the tap can deliver, must not raise it much.
    for (const double wiperPeak : {1.6, 10.0, 100.0}) {
        const double rms = panelRms(wiperPeak);
        INFO(wiperPeak << " V peak at the wiper gives " << rms << " V rms");
        CHECK(rms >= 70.0);
        CHECK(rms <= 130.0);
    }
}

TEST_CASE("la_aa_sidechain: rest is exactly zero and an impulse dies away", "[sanity]") {
    for (const double rate : {44100.0, 96000.0, 192000.0})
        for (const double r37Ohms : {kFlat, 100e3, kMaximumR37}) {
            INFO("rate " << rate << ", R37 " << r37Ohms << " ohm");
            SideChainDrive drive;
            drive.prepare(rate);
            drive.setHfSidechainOhms(r37Ohms);
            SideChainDrive::State state{};
            for (int i = 0; i < 1000; ++i)
                REQUIRE(drive.processSample(state, 0.0) == 0.0);

            double peak = std::abs(drive.processSample(state, 0.1));
            double late = 0.0;
            const std::size_t count = analog_test::samplesFor(rate, 1.0);
            for (std::size_t i = 0; i < count; ++i) {
                const double volts = std::abs(drive.processSample(state, 0.0));
                peak = std::max(peak, volts);
                if (i + 100 >= count)
                    late = std::max(late, volts);
            }
            INFO("impulse peak " << peak << " V, 1 s later " << late << " V");
            CHECK(peak > 0.1);
            // Also catches a trapezoidal capacitor loop ringing at half the sample rate.
            CHECK(late <= 1e-3 * peak);
        }
}
