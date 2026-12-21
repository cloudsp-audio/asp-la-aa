// SANITY bands for the first build (plan task la-aa-S1-S2-T01), not accuracy thresholds.
//
// Expected values are calculated from the resistors printed on the drawing (spec §4 S2 netlist:
// R5, R6 68k, R1, R2 100k; R7 1k, the low end of the drawn "1K-2.7K selected") and a 1:10
// transformer with 59 ohm and 3.4 H in the primary and 135 pF across the secondary (spec §4 S1),
// not from the implementation.
//
// Convention under test: lineVolts is the voltage at the input terminals with the cell dark and
// generatorOhms behind it, so the midband gain does not depend on generatorOhms.
#include "devices/la-aa/InputAttenuator.h"
#include "signals/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

using analog::la_aa::AttenuatorVolts;
using analog::la_aa::InputAttenuator;
using analog_test::dbToGain;
using analog_test::gainToDb;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kR6 = 68e3;
constexpr double kR7 = 1.0e3;
constexpr double kR1 = 100e3;
constexpr double kR2 = 100e3;
constexpr double kCompress = 0.0;
constexpr double kLimit = kR7;
// Low enough for the cell's voltage nonlinearity to vanish.
constexpr double kSmallVolts = 1e-3;

std::vector<AttenuatorVolts> run(double rate, double generatorOhms, double hz, double linePeak,
                                 double cellSiemens, double r7Ohms, double seconds = 0.4) {
    InputAttenuator attenuator;
    attenuator.prepare(generatorOhms, rate);
    InputAttenuator::State state{};
    std::vector<AttenuatorVolts> volts;
    const double step = 2.0 * std::numbers::pi * hz / rate;
    const std::size_t count = analog_test::samplesFor(rate, seconds);
    for (std::size_t i = 0; i < count; ++i)
        volts.push_back(attenuator.processSample(
            state, linePeak * std::sin(step * static_cast<double>(i)), cellSiemens, r7Ohms));
    return volts;
}

// RMS over the second half of the run.
double rmsOf(const std::vector<AttenuatorVolts> &volts, double AttenuatorVolts::*node) {
    double sum = 0.0;
    const std::size_t from = volts.size() / 2;
    for (std::size_t i = from; i < volts.size(); ++i)
        sum += volts[i].*node * volts[i].*node;
    return std::sqrt(sum / static_cast<double>(volts.size() - from));
}

double lossDb(const std::vector<AttenuatorVolts> &volts, double AttenuatorVolts::*node) {
    return gainToDb(rmsOf(volts, node) / rmsOf(volts, &AttenuatorVolts::secondary));
}

// Current through R7 into the cell node, from the two nodes above it.
double seriesAmps(const AttenuatorVolts &v) { return (v.secondary - v.tap) / kR6 - v.tap / kR2; }

} // namespace

TEST_CASE("la_aa_attenuator: cell resistance needed per dB of gain reduction", "[sanity]") {
    struct Row {
        double reductionDb;
        double cellOhms;
    };
    // spec §4 S2 table, row "with R2" (LIMIT); every entry recalculated for this test.
    const Row rows[] = {{3.0, 73e3},    {6.0, 30.3e3}, {10.0, 13.9e3},
                        {20.0, 3.35e3}, {30.0, 990.0}, {40.0, 310.0}};
    const auto cellLossDb = [](double cellSiemens) {
        return lossDb(run(48000.0, 600.0, 1000.0, kSmallVolts, cellSiemens, kLimit),
                      &AttenuatorVolts::cell);
    };
    const double dark = cellLossDb(0.0);
    for (const Row &row : rows) {
        const double reduction = dark - cellLossDb(1.0 / row.cellOhms);
        INFO("cell " << row.cellOhms << " ohm");
        CHECK_THAT(reduction, WithinAbs(row.reductionDb, 0.5));
    }
}

TEST_CASE("la_aa_attenuator: dark loss and tap floor", "[sanity]") {
    const auto loss = [](double cellSiemens, double r7Ohms, double AttenuatorVolts::*node) {
        return lossDb(run(48000.0, 600.0, 1000.0, kSmallVolts, cellSiemens, r7Ohms), node);
    };
    CHECK_THAT(loss(0.0, kLimit, &AttenuatorVolts::cell), WithinAbs(-7.5, 0.3));
    CHECK_THAT(loss(0.0, kCompress, &AttenuatorVolts::cell), WithinAbs(-7.5, 0.3));
    CHECK_THAT(loss(0.0, kCompress, &AttenuatorVolts::tap), WithinAbs(-7.5, 0.3));
    // 1k / 69k = -36.8 dB without R2; R2 across the tap makes it -36.9 dB [calc].
    constexpr double shortedCell = 100.0;
    CHECK_THAT(loss(shortedCell, kLimit, &AttenuatorVolts::tap), WithinAbs(-36.9, 0.5));
    CHECK(loss(shortedCell, kCompress, &AttenuatorVolts::tap) < -80.0);
}

TEST_CASE("la_aa_attenuator: midband level at the cell", "[sanity]") {
    // Terminals to secondary 10 x 432/491 = +18.9 dB, then -7.5 dB in LIMIT.
    for (const double generatorOhms : {0.0, 600.0}) {
        INFO("generator " << generatorOhms << " ohm");
        const double rms = rmsOf(run(48000.0, generatorOhms, 1000.0, kSmallVolts, 0.0, kLimit),
                                 &AttenuatorVolts::cell);
        const double measuredDb = gainToDb(rms * std::numbers::sqrt2 / kSmallVolts);
        CHECK_THAT(measuredDb, WithinAbs(11.4, 0.5));
        InputAttenuator attenuator;
        attenuator.prepare(generatorOhms, 48000.0);
        CHECK_THAT(gainToDb(attenuator.darkMidbandGain()), WithinAbs(measuredDb, 0.25));
    }
}

TEST_CASE("la_aa_attenuator: input transformer response", "[sanity]") {
    struct Point {
        double hz;
        double from600Ohm;
        double bandDb;
    };
    // Calculated with this unit's 43.2k load. The catalogue curve (-1.75 dB at 20 Hz, -0.9 dB at
    // 20 kHz) belongs to the rated 60k load, where the same parts give -1.9 and -1.1 dB; its
    // points also lie inside these bands.
    const Point points[] = {
        {20.0, -1.4, 0.6}, {30.0, -0.7, 0.4}, {10000.0, -0.2, 0.4}, {20000.0, -0.8, 0.6}};
    for (const double rate : {96000.0, 192000.0}) {
        const auto levelDb = [rate](double generatorOhms, double hz) {
            return gainToDb(rmsOf(run(rate, generatorOhms, hz, kSmallVolts, 0.0, kLimit, 1.0),
                                  &AttenuatorVolts::secondary));
        };
        for (const Point &point : points) {
            INFO("rate " << rate << ", " << point.hz << " Hz");
            CHECK_THAT(levelDb(600.0, point.hz) - levelDb(600.0, 1000.0),
                       WithinAbs(point.from600Ohm, point.bandDb));
            // A low-impedance source flattens the transformer (spec §4 S1).
            CHECK_THAT(levelDb(0.0, point.hz) - levelDb(0.0, 1000.0), WithinAbs(0.0, 0.3));
        }
    }
}

// Kirchhoff's current law at the tap and the cell from the returned voltages alone (plan task
// la-aa-S1-S2-T11). The cell node feeds GAIN as v - even * share * |v|, share = the cell's part of
// the node's conductance; the tap keeps the plain solution, so v follows from the tap and R7.
// `even` may be refitted, so it is read back from the device at the loudest sample and has to fit
// every other sample. Its range is 0.5 to 2.5 times the fitted 0.004; la_aa_harmonics_map checks
// the second harmonic it makes against the reference plugin.
TEST_CASE("la_aa_attenuator: the solved voltages satisfy the circuit up to 39 V", "[sanity]") {
    constexpr double loudVolts = 9.76; // above a full-scale sine of the device
    for (const double r7Ohms : {kCompress, kLimit})
        for (const double cellOhms : {100e3, 30e3, 3.35e3, 300.0})
            for (const double levelDb : {-20.0, 0.0, 12.0}) {
                INFO("R7 " << r7Ohms << ", cell " << cellOhms << " ohm, " << levelDb
                           << " dB re 9.76 V");
                const std::vector<AttenuatorVolts> volts =
                    run(48000.0, 600.0, 1000.0, loudVolts * dbToGain(levelDb), 1.0 / cellOhms,
                        r7Ohms, 0.1);
                const auto nodeVolts = [&](const AttenuatorVolts &v) {
                    return v.tap - r7Ohms * seriesAmps(v);
                };
                const double feedOhms = r7Ohms + kR6 * kR2 / (kR6 + kR2);
                const double share =
                    (1.0 / cellOhms) / (1.0 / cellOhms + 1.0 / kR1 + 1.0 / feedOhms);
                const AttenuatorVolts loudest =
                    *std::max_element(volts.begin(), volts.end(), [](const auto &a, const auto &b) {
                        return std::abs(a.cell) < std::abs(b.cell);
                    });
                const double loudestNode = nodeVolts(loudest);
                const double even = (loudestNode - loudest.cell) / (share * std::abs(loudestNode));
                INFO("even-order amount read back from the device: " << even);
                CHECK(even > 0.5 * 0.004);
                CHECK(even < 2.5 * 0.004);

                double worstAmps = 0.0;
                double worstVolts = 0.0;
                for (const AttenuatorVolts &v : volts) {
                    const double node = nodeVolts(v);
                    const double atCell = seriesAmps(v) - node / kR1 - node / cellOhms;
                    worstAmps = std::max(worstAmps, std::abs(atCell));
                    const double fed = node - even * share * std::abs(node);
                    worstVolts = std::max(worstVolts, std::abs(v.cell - fed));
                }
                // -80 dB: far below the cell's own harmonics.
                CHECK(worstAmps <= 1e-4 * std::abs(seriesAmps(loudest)));
                CHECK(worstVolts <= 1e-4 * std::abs(loudestNode));
            }
}
