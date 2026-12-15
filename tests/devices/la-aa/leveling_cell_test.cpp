// Gates on the cell alone (plan tasks la-aa-S1-S2-T12, T14, T17 and T20), driven with panel volts.
//
// Expected values follow from the cell equations, solved here on their own. In a steady state the
// traps take as much as they hand back, so the mean of the carriers is K (mean light). Constants
// are read from the device, and the drive is set by the conductance it has to give, so a refit does
// not touch this test.
//
// The panel is always driven with AC: a capacitor couples it to its driver.
#include "devices/la-aa/LevelingAmpValues.h"
#include "devices/la-aa/OptoCell.h"
#include "signals/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

using analog::la_aa::OptoCell;
using analog_test::samplesFor;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
namespace values = analog::la_aa::values;

namespace {

// dsp-metrics "Static transfer curve": +/-0.5 dB. A dB of conductance moves gain reduction by at
// most 1 dB.
constexpr double kStaticDb = 0.5;
// dsp-metrics "Time constants": +/-10 %.
constexpr double kTimeRatio = 0.10;

double conductanceDb(double siemens) { return 20.0 * std::log10(siemens); }

OptoCell preparedCell(double rate) {
    OptoCell cell;
    cell.prepare(rate);
    return cell;
}

double meanSiemensOfSine(double rate, double hz, double panelRms, double offsetVolts = 0.0) {
    const OptoCell cell = preparedCell(rate);
    OptoCell::State state{};
    const double step = 2.0 * std::numbers::pi * hz / rate;
    const double peak = panelRms * std::numbers::sqrt2;
    const std::size_t total = samplesFor(rate, 40.0);
    const std::size_t averaged = samplesFor(rate, 0.1);
    double sum = 0.0;
    for (std::size_t i = 0; i < total; ++i) {
        cell.processSample(state, offsetVolts + peak * std::sin(step * static_cast<double>(i)));
        if (i >= total - averaged)
            sum += cell.siemens(state);
    }
    return sum / static_cast<double>(averaged);
}

// K (mean light) for a steady sine, in V/us. The light is the speed of the charge P in the panel:
// dP/dt = a (|v - P| - V0)^2 towards v, and 0 while |v - P| is below V0. By Runge-Kutta steps far
// shorter than a sample.
double settledCarriers(double panelRms, double hz) {
    constexpr int cycles = 100;
    constexpr int averagedCycles = 10;
    constexpr int stepsPerCycle = 2000;
    const double step = 1.0 / (hz * stepsPerCycle);
    const double peak = panelRms * std::numbers::sqrt2;
    const auto speed = [&](double halfSteps, double charge) {
        const double field = peak * std::sin(std::numbers::pi * halfSteps / stepsPerCycle) - charge;
        const double over = std::max(std::abs(field) - values::lightThresholdVolts, 0.0);
        return std::copysign(values::panelChargeRate * over * over, field);
    };
    double charge = 0.0;
    double moved = 0.0;
    for (int i = 0; i < cycles * stepsPerCycle; ++i) {
        const double at = 2.0 * (i % stepsPerCycle);
        const double a = speed(at, charge);
        const double b = speed(at + 1.0, charge + 0.5 * step * a);
        const double c = speed(at + 1.0, charge + 0.5 * step * b);
        const double d = speed(at + 2.0, charge + step * c);
        const double change = step * (a + 2.0 * b + 2.0 * c + d) / 6.0;
        charge += change;
        if (i >= (cycles - averagedCycles) * stepsPerCycle)
            moved += std::abs(change);
    }
    return values::lightSiemens * moved * hz / averagedCycles * 1.0e-6;
}

// Panel volts that settle at a conductance.
double panelRmsFor(double carriers, double hz) {
    double low = 1.0;
    double high = 1000.0;
    for (int i = 0; i < 30; ++i) {
        const double middle = 0.5 * (low + high);
        (settledCarriers(middle, hz) < carriers ? low : high) = middle;
    }
    return low;
}

// Shallow reduction, about 7 dB, and deep reduction.
constexpr double kShallowSiemens = 7.6e-6;
constexpr double kMemorySiemens = 3.5e-5;
constexpr double kDeepSiemens = 2.0e-4;

double expectedSiemens(double carriers) { return values::darkSiemens + carriers; }

// The cell equations for a constant mean light, by Runge-Kutta steps far shorter than a sample. The
// fast trap holds Mi N / (N + hi) at every moment, so each change of the carriers also moves
// Mi hi / (N + hi)^2 of it into or out of that trap.
struct Reference {
    double carriers = 0.0;
    double middleFill = 0.0;
    double slowFill = 0.0;

    [[nodiscard]] Reference plus(const Reference &by, double scale) const {
        return {carriers + scale * by.carriers, middleFill + scale * by.middleFill,
                slowFill + scale * by.slowFill};
    }

    [[nodiscard]] Reference slope(double litCarriers) const {
        const auto filling = [this](const values::TrapValues &trap, double fill) {
            return trap.emptyRate * (carriers / trap.halfSiemens * (1.0 - fill) - fill);
        };
        const double middle = filling(values::middleTrap, middleFill);
        const double slow = filling(values::slowTrap, slowFill);
        const double room = carriers + values::trapHalfSiemens;
        const double fastLoad = values::trapStoreSiemens * values::trapHalfSiemens / (room * room);
        return {(values::lightRate * (litCarriers - carriers) -
                 values::middleTrap.storeSiemens * middle - values::slowTrap.storeSiemens * slow) /
                    (1.0 + fastLoad),
                middle, slow};
    }

    void run(double seconds, double litCarriers) {
        constexpr double step = 2.0e-6;
        for (long i = std::lround(seconds / step); i > 0; --i) {
            const Reference a = slope(litCarriers);
            const Reference b = plus(a, 0.5 * step).slope(litCarriers);
            const Reference c = plus(b, 0.5 * step).slope(litCarriers);
            const Reference d = plus(c, step).slope(litCarriers);
            *this = plus(a, step / 6.0).plus(b, step / 3.0).plus(c, step / 3.0).plus(d, step / 6.0);
        }
    }
};

} // namespace

TEST_CASE("la_aa_cell: a rested cell has exactly the dark conductance", "[gate]") {
    for (const double rate : {44100.0, 192000.0}) {
        INFO("sample rate " << rate);
        const OptoCell cell = preparedCell(rate);
        OptoCell::State state{};
        CHECK(cell.siemens(state) == values::darkSiemens);
        for (std::size_t i = 0; i < samplesFor(rate, 1.0); ++i)
            cell.processSample(state, 0.0);
        CHECK(cell.siemens(state) == values::darkSiemens);
    }
    // "Many megohms" [SVC-6].
    CHECK(values::darkSiemens <= 1.0e-6);
}

TEST_CASE("la_aa_cell: the settled conductance is that of the mean light", "[gate]") {
    // 100 Hz gives less light than 2 kHz from the same volts. 79 V is near the ceiling of the
    // driver.
    for (const double hz : {100.0, 2000.0, 10000.0})
        for (const double panelRms : {panelRmsFor(kDeepSiemens, 2000.0), 79.0}) {
            const double expected = conductanceDb(expectedSiemens(settledCarriers(panelRms, hz)));
            for (const double rate : {44100.0, 192000.0}) {
                const double settled = conductanceDb(meanSiemensOfSine(rate, hz, panelRms));
                INFO(panelRms << " V rms at " << hz << " Hz, sample rate " << rate << ": "
                              << settled << ", expected " << expected << " dB re 1 S");
                CHECK_THAT(settled, WithinAbs(expected, kStaticDb));
            }
        }
}

// Both half-cycles give the same light in the end, whatever pushes one of them further.
TEST_CASE("la_aa_cell: an uneven drive settles at the light of an even one", "[gate]") {
    for (const double carriers : {kMemorySiemens, kDeepSiemens}) {
        const double panelRms = panelRmsFor(carriers, 10000.0);
        const double even = conductanceDb(expectedSiemens(carriers));
        for (const double rate : {44100.0, 192000.0}) {
            const double uneven =
                conductanceDb(meanSiemensOfSine(rate, 10000.0, panelRms, 0.3 * panelRms));
            INFO(panelRms << " V rms with an offset of 30 %, sample rate " << rate << ": " << uneven
                          << ", without offset " << even << " dB re 1 S");
            CHECK_THAT(uneven, WithinAbs(even, kStaticDb));
        }
    }
}

TEST_CASE("la_aa_cell: finite and bounded at any panel voltage", "[gate]") {
    // The panel driver cannot pass its supply, nor can the charge, so this is the most light.
    const double mostOver = 2.0 * values::supplyVolts;
    const double mostSiemens = expectedSiemens(values::lightSiemens * values::panelChargeRate *
                                               mostOver * mostOver * 1.0e-6);
    const auto isFill = [](double fill) { return fill >= 0.0 && fill <= 1.0; };
    for (const double rate :
         {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 384000.0, 3072000.0}) {
        const OptoCell cell = preparedCell(rate);
        for (const double volts : {1e-300, 1e-6, 1.0, 150.0, 1e4, 1e12, 1e300}) {
            INFO("sample rate " << rate << ", " << volts << " V");
            bool inRange = true;
            OptoCell::State state{};
            const auto drive = [&](std::size_t samples, auto &&panelVolts) {
                for (std::size_t i = 0; i < samples; ++i) {
                    cell.processSample(state, panelVolts(i));
                    const double siemens = cell.siemens(state);
                    inRange = inRange && siemens >= values::darkSiemens &&
                              siemens <= mostSiemens * (1.0 + 1e-9) &&
                              isFill(state.middleTrapFill) && isFill(state.slowTrapFill) &&
                              std::abs(state.panelCharge) <= values::supplyVolts;
                }
            };
            drive(200000, [&](std::size_t) { return volts; });
            drive(200000, [&](std::size_t i) { return i % 2 == 0 ? volts : -volts; });
            drive(200000, [](std::size_t) { return 0.0; });
            CHECK(inRange);
        }
    }
}

// The first part of the decay is the carriers and the fast trap, the last seconds are the others.
TEST_CASE("la_aa_cell: the decay after a burst follows the equations", "[gate]") {
    constexpr double hz = 2000.0;
    for (const double carriers : {kShallowSiemens, kDeepSiemens})
        for (const double burstSeconds : {0.3, 5.0}) {
            const double panelRms = panelRmsFor(carriers, hz);
            Reference expected;
            expected.run(burstSeconds, carriers);
            std::vector<double> expectedDb;
            constexpr double steps[] = {0.02, 0.03, 0.15, 0.3, 0.5, 1.0, 2.0};
            for (const double step : steps) {
                expected.run(step, 0.0);
                expectedDb.push_back(conductanceDb(expectedSiemens(expected.carriers)));
            }
            for (const double rate : {44100.0, 192000.0}) {
                const OptoCell cell = preparedCell(rate);
                OptoCell::State state{};
                const double turn = 2.0 * std::numbers::pi * hz / rate;
                for (std::size_t i = 0; i < samplesFor(rate, burstSeconds); ++i)
                    cell.processSample(state, panelRms * std::numbers::sqrt2 *
                                                  std::sin(turn * static_cast<double>(i)));
                double seconds = 0.0;
                for (std::size_t point = 0; point < expectedDb.size(); ++point) {
                    for (std::size_t i = 0; i < samplesFor(rate, steps[point]); ++i)
                        cell.processSample(state, 0.0);
                    seconds += steps[point];
                    INFO(panelRms << " V rms for " << burstSeconds << " s, sample rate " << rate
                                  << ", " << seconds << " s after it");
                    CHECK_THAT(conductanceDb(cell.siemens(state)),
                               WithinAbs(expectedDb[point], kStaticDb));
                }
            }
        }
}

// Memory is charge that the conductance does not show. Charge that it does show also shortens the
// second rise, so the comparison is with the part of the first rise above the same starting
// conductance: a cell without memory takes equally long for both. A measured DIY cell rises from
// 2.2 to 3.5 dB of gain reduction in about 0.28 s from rest and 0.04 s after the same pause
// [PAPER-13].
TEST_CASE("la_aa_cell: recharging after a burst is faster than from rest", "[gate]") {
    constexpr double rate = 48000.0;
    const double panelPeak = panelRmsFor(kMemorySiemens, 1000.0) * std::numbers::sqrt2;
    const OptoCell cell = preparedCell(rate);
    const double step = 2.0 * std::numbers::pi * 1000.0 / rate;
    const std::size_t second = samplesFor(rate, 1.0);
    const auto burst = [&](OptoCell::State &state) {
        std::vector<double> siemens;
        for (std::size_t i = 0; i < second; ++i) {
            siemens.push_back(cell.siemens(state));
            cell.processSample(state, panelPeak * std::sin(step * static_cast<double>(i)));
        }
        return siemens;
    };
    const auto secondsTo = [](const std::vector<double> &siemens, double level) {
        const auto reached = std::find_if(siemens.begin(), siemens.end(),
                                          [level](double value) { return value >= level; });
        return static_cast<double>(reached - siemens.begin()) / rate;
    };
    OptoCell::State state{};
    const std::vector<double> first = burst(state);
    for (std::size_t i = 0; i < second; ++i)
        cell.processSample(state, 0.0);
    const double leftOver = cell.siemens(state);
    const double half = 0.5 * first.back();
    REQUIRE(leftOver < half);

    const double firstRise = secondsTo(first, half) - secondsTo(first, leftOver);
    const double secondRise = secondsTo(burst(state), half);
    INFO("from " << leftOver << " S to " << half << " S: " << firstRise << " s in the first burst, "
                 << secondRise << " s after a burst 1 s earlier");
    CHECK(secondRise < (1.0 - kTimeRatio) * firstRise);
}

TEST_CASE("la_aa_cell: settleSeconds is the decay of the slowest mode at rest", "[gate]") {
    constexpr double rate = 44100.0;
    const OptoCell cell = preparedCell(rate);
    OptoCell::State state{};
    for (std::size_t i = 0; i < samplesFor(rate, 0.05); ++i)
        cell.processSample(state, 50.0);
    const auto carriersAfter = [&](double seconds) {
        for (std::size_t i = 0; i < samplesFor(rate, seconds); ++i)
            cell.processSample(state, 0.0);
        return cell.siemens(state) - values::darkSiemens;
    };
    // Late enough for the faster modes to be gone and the cell to be almost empty.
    constexpr double apartSeconds = 50.0;
    const double early = carriersAfter(200.0);
    const double late = carriersAfter(apartSeconds);
    const double measuredSeconds = std::log(1e6) * apartSeconds / std::log(early / late);
    CHECK_THAT(OptoCell::settleSeconds(), WithinRel(measuredSeconds, kTimeRatio));
}
