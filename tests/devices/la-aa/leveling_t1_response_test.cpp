// Input transformer against the maker's catalogue curve (plan task la-aa-S1-S2-T10, spec §4 S1).
// Reference: PUBLISHED curve [MFR-3], read from the scan to about +/-0.05 dB. Limits: dsp-metrics
// "Frequency response", +/-0.5 dB pass and +/-0.2 dB target, with nothing added for the reading.
//
// The curve belongs to a 60k load, but this unit loads the transformer with 43k and no setting
// gives 60k. Every load G only adds a constant to 1 / response, so two loads the device does offer
// (cell dark and cell shorted) give the response at 60k exactly, without knowing the parts inside.
// For the unit's own load and for a 0 ohm generator the published curve is converted instead.
#include "common/SpectrumAnalysis.h"
#include "devices/la-aa/InputAttenuator.h"
#include "signals/TestSignals.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <complex>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <vector>

using analog::la_aa::InputAttenuator;
using analog_test::Complex;
using analog_test::gainToDb;

namespace {

constexpr double kPassDb = 0.5;
constexpr double kTargetDb = 0.2;

struct CataloguePoint {
    double hz; // multiples of 5 Hz: whole cycles in the reading window
    double db;
};
constexpr CataloguePoint kCatalogue[] = {
    {20.0, -1.74},    {25.0, -1.32},    {30.0, -1.00},    {40.0, -0.52},   {50.0, -0.22},
    {70.0, 0.0},      {100.0, 0.0},     {1000.0, 0.0},    {5000.0, 0.0},   {10000.0, -0.05},
    {12500.0, -0.26}, {15000.0, -0.46}, {17500.0, -0.70}, {20000.0, -0.94}};
constexpr double kMiddleHz = 1000.0;

// PUBLISHED resistors [SVC-2 p9] in LIMIT, with R7 at the low end of its drawn range [SCH-1].
constexpr double kR5 = 68e3, kR6 = 68e3, kR7 = 1.0e3, kR1 = 100e3, kR2 = 100e3;
constexpr double kRatedLoadOhms = 60e3;
constexpr double kTurnsSquared = 100.0;
// ASSUMED [FOR-12]; decides the 0 ohm case, where it is the only source resistance left.
constexpr double kPrimaryOhms = 59.0;
constexpr double kDarkCell = 0.0;
constexpr double kShortedCell = 0.01;

double parallel(double a, double b) { return a * b / (a + b); }

double secondaryLoadOhms(double cellSiemens) {
    const double cellNodeOhms = 1.0 / (1.0 / kR1 + cellSiemens);
    return parallel(kR5, kR6 + parallel(kR2, kR7 + cellNodeOhms));
}

// Secondary over line voltage for one settled, quiet sine.
Complex response(double rate, double generatorOhms, double hz, double cellSiemens, double peak) {
    constexpr double settleSeconds = 0.6, readingSeconds = 0.2;
    InputAttenuator attenuator;
    attenuator.prepare(generatorOhms, rate);
    InputAttenuator::State state{};
    const std::size_t from = analog_test::samplesFor(rate, settleSeconds);
    const std::size_t end = from + analog_test::samplesFor(rate, readingSeconds);
    const double step = 2.0 * std::numbers::pi * hz / rate;
    Complex in(0.0, 0.0), out(0.0, 0.0);
    for (std::size_t i = 0; i < end; ++i) {
        const double angle = step * static_cast<double>(i);
        const double volts = peak * std::sin(angle);
        const double secondary = attenuator.processSample(state, volts, cellSiemens, kR7).secondary;
        if (i >= from) {
            in += volts * std::polar(1.0, -angle);
            out += secondary * std::polar(1.0, -angle);
        }
    }
    return out / in;
}

Complex atRatedLoad(double rate, double generatorOhms, double hz, double peak) {
    const double dark = 1.0 / secondaryLoadOhms(kDarkCell);
    const double shorted = 1.0 / secondaryLoadOhms(kShortedCell);
    const Complex inverseDark = 1.0 / response(rate, generatorOhms, hz, kDarkCell, peak);
    const Complex inverseShorted = 1.0 / response(rate, generatorOhms, hz, kShortedCell, peak);
    const Complex slope = (inverseShorted - inverseDark) / (shorted - dark);
    return 1.0 / (inverseDark + slope * (1.0 / kRatedLoadOhms - dark));
}

// What the catalogue's loss becomes with another source and load. The loss of a shunt inductance or
// capacitance behind a resistive source is 1 + (R X)^2, R = everything resistive in parallel.
double convertedDb(double catalogueDb, double generatorOhms, double loadOhms) {
    const auto shuntedBy = [](double generator, double load) {
        return parallel(generator + kPrimaryOhms, load / kTurnsSquared);
    };
    const double scale = shuntedBy(generatorOhms, loadOhms) / shuntedBy(600.0, kRatedLoadOhms);
    const double excess = std::pow(10.0, -catalogueDb / 10.0) - 1.0;
    return -10.0 * std::log10(1.0 + scale * scale * excess);
}

struct Curve {
    const char *name;
    double generatorOhms;
    bool ratedLoad;
};
constexpr Curve kCurves[] = {{"600 ohm, rated 60k load, catalogue as printed", 600.0, true},
                             {"600 ohm, this unit's 43k load, catalogue converted", 600.0, false},
                             {"0 ohm, this unit's 43k load, catalogue converted", 0.0, false}};

void compare(const std::vector<double> &rates) {
    analog_test::Rng rng(0x7101ull ^ Catch::getSeed());
    const double unitLoadOhms = secondaryLoadOhms(kDarkCell);
    for (const double rate : rates)
        for (const Curve &curve : kCurves) {
            const double peak = 1e-3 * analog_test::dbToGain(rng.uniform(-3.0, 3.0));
            const auto levelDb = [&](double hz) {
                return gainToDb(std::abs(
                    curve.ratedLoad ? atRatedLoad(rate, curve.generatorOhms, hz, peak)
                                    : response(rate, curve.generatorOhms, hz, kDarkCell, peak)));
            };
            const double middleDb = levelDb(kMiddleHz);
            double worst = 0.0, worstHz = kMiddleHz;
            std::ostringstream line;
            line << std::fixed << std::setprecision(2) << rate / 1000.0 << " kHz, " << curve.name
                 << ", dB (expected):";
            for (const CataloguePoint &point : kCatalogue) {
                const double measured = levelDb(point.hz) - middleDb;
                const double expected =
                    curve.ratedLoad ? point.db
                                    : convertedDb(point.db, curve.generatorOhms, unitLoadOhms);
                if (std::abs(measured - expected) > std::abs(worst)) {
                    worst = measured - expected;
                    worstHz = point.hz;
                }
                if (point.hz <= 30.0 || point.hz >= 10000.0)
                    line << "  " << std::lround(point.hz) << " Hz " << measured << " (" << expected
                         << ")";
            }
            line << "; worst error " << worst << " dB at " << worstHz << " Hz, limit " << kPassDb
                 << (std::abs(worst) <= kTargetDb ? ", target met" : "");
            std::cout << "[la_aa_t1_response] " << line.str() << std::endl;
            INFO(line.str());
            CHECK(std::abs(worst) <= kPassDb);
        }
}

} // namespace

// The rates this stage runs at by default: 2x oversampling, so never below 88.2 kHz.
TEST_CASE("la_aa_t1_response: rates from 88.2 kHz", "[t1_response_default]") {
    compare({88200.0, 96000.0, 176400.0, 192000.0});
}

TEST_CASE("la_aa_t1_response: 44.1 and 48 kHz without oversampling", "[t1_response_1x]") {
    compare({44100.0, 48000.0});
}
