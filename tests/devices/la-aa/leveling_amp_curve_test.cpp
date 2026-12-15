// Idle point and open-loop working curve of the line amplifier (plan task la-aa-S3-S5-T01).
// Every expected value is SIMULATED, see AmplifierReference.h. Nothing here is a measurement.
#include "devices/la-aa/AmplifierCurve.h"
#include "devices/la-aa/AmplifierReference.h"
#include "signals/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>

using namespace amplifier_reference;
using analog::la_aa::AmplifierCurve;
using analog_test::gainToDb;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

// dsp-metrics "Static transfer curve".
constexpr double kCurveToleranceDb = 0.5;
// dsp-metrics has no limit for DC voltages. The reference uses the same tube laws and resistors, so
// only a wrong circuit can move a node by more than this.
constexpr double kIdleTolerance = 0.01;
// Rounding and the stop limit of the circuit solve, far below anything audible.
constexpr double kNumericalVolts = 1e-9;

std::unique_ptr<AmplifierCurve> makeCurve(double r22Ohms) {
    auto curve = std::make_unique<AmplifierCurve>();
    REQUIRE(curve->prepare(r22Ohms, kLoadOhms));
    return curve;
}

} // namespace

TEST_CASE("la_aa_amp_curve: idle voltages", "[gate][simulated]") {
    for (const Reference &reference : kReferences) {
        INFO("R22 " << reference.r22Ohms);
        const auto curve = makeCurve(reference.r22Ohms);
        const auto &idle = curve->idle();
        CHECK_THAT(idle.railVolts, WithinRel(reference.idle.rail, kIdleTolerance));
        CHECK_THAT(idle.firstPlate, WithinRel(reference.idle.firstPlate, kIdleTolerance));
        CHECK_THAT(idle.firstCathode, WithinRel(reference.idle.firstCathode, kIdleTolerance));
        CHECK_THAT(idle.secondPlate, WithinRel(reference.idle.secondPlate, kIdleTolerance));
        CHECK_THAT(idle.secondCathode, WithinRel(reference.idle.secondCathode, kIdleTolerance));
        CHECK_THAT(idle.upperPlate, WithinRel(reference.idle.upperPlate, kIdleTolerance));
        CHECK_THAT(idle.outputNode, WithinRel(reference.idle.outputNode, kIdleTolerance));
        CHECK_THAT(idle.lowerCathode, WithinRel(reference.idle.lowerCathode, kIdleTolerance));
        CHECK_THAT(idle.feedbackNode, WithinRel(reference.idle.feedbackNode, kIdleTolerance));
    }
}

TEST_CASE("la_aa_amp_curve: open-loop gain and small-signal values", "[gate][simulated]") {
    for (const Reference &reference : kReferences) {
        INFO("R22 " << reference.r22Ohms);
        const auto curve = makeCurve(reference.r22Ohms);
        CHECK_THAT(gainToDb(curve->at(0.0).slope),
                   WithinAbs(reference.openLoopDb, kCurveToleranceDb));
        const auto &small = curve->smallSignal();
        CHECK_THAT(gainToDb(small.secondStageGain / reference.secondStageGain),
                   WithinAbs(0.0, kCurveToleranceDb));
        CHECK_THAT(gainToDb(small.outputOhms / reference.outputOhms),
                   WithinAbs(0.0, kCurveToleranceDb));
        CHECK_THAT(gainToDb(small.firstStageOhms / reference.firstStageOhms),
                   WithinAbs(0.0, kCurveToleranceDb));
        // (gm + gp) / gm of one triode: only its excess over 1 carries information.
        CHECK_THAT(small.feedbackWeight, WithinAbs(reference.feedbackWeight, 0.001));
    }
}

TEST_CASE("la_aa_amp_curve: follows the circuit from idle to both limits", "[gate][simulated]") {
    for (const Reference &reference : kReferences) {
        INFO("R22 " << reference.r22Ohms);
        const auto curve = makeCurve(reference.r22Ohms);
        for (const CurveReference &point : reference.curve) {
            const double volts = curve->at(point.gridVolts).volts;
            INFO("grid " << point.gridVolts << " V: " << volts << " V, expected "
                         << point.outputVolts << " V");
            CHECK(volts * point.outputVolts > 0.0);
            CHECK_THAT(gainToDb(std::abs(volts / point.outputVolts)),
                       WithinAbs(0.0, kCurveToleranceDb));
        }
    }
}

TEST_CASE("la_aa_amp_curve: exactly zero at zero, never falls, constant far out", "[gate]") {
    for (const double r22Ohms : {20e3, 33e3, 68e3, 100e3}) {
        INFO("R22 " << r22Ohms);
        const auto curve = makeCurve(r22Ohms);
        CHECK(curve->at(0.0).volts == 0.0);
        CHECK(curve->at(-0.0).volts == 0.0);

        constexpr int steps = 100000;
        constexpr double reach = 0.5;
        const double idleSlope = curve->at(0.0).slope;
        double previous = curve->at(-reach).volts;
        double largestFall = 0.0;
        double smallestSlope = 0.0;
        double largestSlopeError = 0.0;
        for (int i = 1; i <= steps; ++i) {
            const double grid = reach * (2.0 * i / steps - 1.0);
            const auto point = curve->at(grid);
            largestFall = std::max(largestFall, previous - point.volts);
            smallestSlope = std::min(smallestSlope, point.slope);
            previous = point.volts;
        }
        CHECK(largestFall <= kNumericalVolts);
        CHECK(smallestSlope >= -kNumericalVolts * steps / (2.0 * reach));

        // The slope drives the loop's solver, so it has to belong to the same curve.
        analog_test::Rng rng(20261213);
        for (int i = 0; i < 2000; ++i) {
            const double grid = rng.uniform(-0.2, 0.2);
            constexpr double h = 1e-7;
            const double slope =
                (curve->at(grid + h).volts - curve->at(grid - h).volts) / (2.0 * h);
            largestSlopeError =
                std::max(largestSlopeError, std::abs(slope - curve->at(grid).slope));
        }
        CHECK(largestSlopeError <= 1e-3 * idleSlope);

        for (const double sign : {1.0, -1.0}) {
            const auto limit = curve->at(sign * 10.0);
            CHECK(limit.slope == 0.0);
            for (const double grid : {100.0, 1e6, 1e300}) {
                INFO("grid " << sign * grid << " V");
                CHECK(curve->at(sign * grid).volts == limit.volts);
                CHECK(curve->at(sign * grid).slope == 0.0);
            }
        }
    }
}

TEST_CASE("la_aa_amp_curve: preparing again gives the same curve", "[gate]") {
    const auto fresh = makeCurve(33e3);
    const auto reused = makeCurve(68e3);
    REQUIRE(reused->prepare(33e3, kLoadOhms));
    REQUIRE(reused->prepare(33e3, kLoadOhms));
    for (double grid = -0.3; grid <= 0.3; grid += 0.00137)
        CHECK(reused->at(grid).volts == fresh->at(grid).volts);
    CHECK(reused->idle().feedbackNode == fresh->idle().feedbackNode);
}

TEST_CASE("la_aa_amp_curve: time of one solve", "[record]") {
    const auto curve = std::make_unique<AmplifierCurve>();
    const auto start = std::chrono::steady_clock::now();
    REQUIRE(curve->prepare(33e3, kLoadOhms));
    const std::chrono::duration<double, std::milli> spent =
        std::chrono::steady_clock::now() - start;
    std::cout << "[la_aa_amp_curve] one solve " << spent.count() << " ms\n";
}
