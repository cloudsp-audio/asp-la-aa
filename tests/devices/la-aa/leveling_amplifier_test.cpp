// Line amplifier in its feedback loop with C5 and T2 (plan task la-aa-S3-S5-T02), from the GAIN
// wiper to the 600 ohm load, at both values of R22. Every expected value is SIMULATED, see
// AmplifierReference.h. Nothing here is a measurement.
#include "devices/la-aa/AmplifierReference.h"
#include "devices/la-aa/LevelingAmp.h"
#include "devices/la-aa/OutputAmplifier.h"
#include "signals/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <numbers>
#include <vector>

using namespace amplifier_reference;
using analog::la_aa::OutputAmplifier;
using analog_test::dbToGain;
using analog_test::gainToDb;
using analog_test::kSampleRates;
using analog_test::Rng;
using analog_test::samplesFor;
using Catch::Matchers::WithinAbs;

namespace {

// dsp-metrics "Frequency response", "Phase response" and "Harmonics".
constexpr double kResponseToleranceDb = 0.5;
constexpr double kPhaseToleranceDegrees = 10.0;
constexpr double kPhaseLimitHz = 10000.0;
constexpr double kHarmonicToleranceDb = 2.0;
constexpr double kHarmonicFloorDbc = -80.0;
constexpr double kAudibleFloorDbc = -100.0;
// 120 dB below full scale at the terminals.
constexpr double kRestVolts = 1e-6 * analog::la_aa::LevelingAmpConfig{}.fullScaleVolts;

std::unique_ptr<OutputAmplifier>
makeAmplifier(double r22Ohms, double rate,
              double c4Farads = analog::la_aa::amplifier_values::c4Farads) {
    auto amplifier = std::make_unique<OutputAmplifier>();
    REQUIRE(amplifier->prepare(r22Ohms, rate, kLoadOhms, c4Farads));
    return amplifier;
}

std::vector<double> run(const OutputAmplifier &amplifier, OutputAmplifier::State &state,
                        const std::vector<double> &wiperVolts) {
    std::vector<double> out;
    out.reserve(wiperVolts.size());
    for (const double volts : wiperVolts)
        out.push_back(amplifier.processSample(state, volts));
    return out;
}

double largest(const std::vector<double> &volts) {
    double peak = 0.0;
    for (const double value : volts)
        peak = std::max(peak, std::abs(value));
    return peak;
}

bool allFinite(const std::vector<double> &volts) {
    return std::all_of(volts.begin(), volts.end(), [](double v) { return std::isfinite(v); });
}

std::vector<double> tone(double rate, double hz, double peak, double seconds) {
    const double step = 2.0 * std::numbers::pi * hz / rate;
    std::vector<double> volts(samplesFor(rate, seconds));
    for (std::size_t i = 0; i < volts.size(); ++i)
        volts[i] = peak * std::sin(step * static_cast<double>(i));
    return volts;
}

// Sum of volts[n] e^{-jwn} from sample `from` on.
std::complex<double> correlate(const std::vector<double> &volts, std::size_t from,
                               double fraction) {
    const double omega = 2.0 * std::numbers::pi * fraction;
    const double cosine = std::cos(omega);
    const double sine = std::sin(omega);
    double c = 1.0, s = 0.0, re = 0.0, im = 0.0;
    for (std::size_t n = from; n < volts.size(); ++n) {
        re += volts[n] * c;
        im -= volts[n] * s;
        const double next = c * cosine - s * sine;
        s = s * cosine + c * sine;
        c = next;
    }
    return {re, im};
}

struct Distortion {
    double levelDbm = 0.0; // of the fundamental
    double thdPercent = 0.0;
    std::array<double, kHighestHarmonic + 1> dbc{}; // by order, from 2
};

// Settled tone. 0.6 s is about six time constants of C5 with T2; hz / 10 must be an integer.
Distortion measureTone(const OutputAmplifier &amplifier, double rate, double hz, double wiperPeak) {
    constexpr double settleSeconds = 0.6;
    constexpr double windowSeconds = 0.1;
    OutputAmplifier::State state{};
    const std::vector<double> out =
        run(amplifier, state, tone(rate, hz, wiperPeak, settleSeconds + windowSeconds));
    const std::size_t window = samplesFor(rate, windowSeconds);
    const auto peakOf = [&](int order) {
        return 2.0 * std::abs(correlate(out, out.size() - window, order * hz / rate)) /
               static_cast<double>(window);
    };
    const double fundamental = peakOf(1);
    Distortion result;
    result.levelDbm = gainToDb(fundamental / kZeroDbmPeakVolts);
    double squares = 0.0;
    for (int order = 2; order <= kHighestHarmonic; ++order) {
        const double ratio = peakOf(order) / fundamental;
        result.dbc[static_cast<std::size_t>(order)] = gainToDb(ratio + 1e-15);
        squares += ratio * ratio;
    }
    result.thdPercent = 100.0 * std::sqrt(squares);
    return result;
}

// Distortion with the fundamental at levelDbm at the load.
Distortion measureAtLevel(const OutputAmplifier &amplifier, const Reference &reference, double rate,
                          double hz, double levelDbm) {
    double peak = kZeroDbmPeakVolts * dbToGain(levelDbm - reference.gainDb);
    Distortion result = measureTone(amplifier, rate, hz, peak);
    for (int i = 0; i < 12 && std::abs(levelDbm - result.levelDbm) > 0.005; ++i) {
        peak *= dbToGain(levelDbm - result.levelDbm);
        result = measureTone(amplifier, rate, hz, peak);
    }
    return result;
}

void printRecord(double r22Ohms, const HarmonicReference &wanted, const Distortion &got) {
    std::cout << "[la_aa_amp] R22 " << r22Ohms / 1000.0 << "k, " << wanted.hz << " Hz, "
              << wanted.levelDbm << " dBm (reached " << got.levelDbm << "): THD " << got.thdPercent
              << " % (simulated " << wanted.thdPercent << " %);";
    for (int order = 2; order <= 5; ++order)
        std::cout << " H" << order << " " << got.dbc[static_cast<std::size_t>(order)] << " ("
                  << wanted.dbc[static_cast<std::size_t>(order - 2)] << ")";
    std::cout << " dBc\n";
}

constexpr double kImpulseVolts = 1e-4; // 60 dB below the start of clipping

std::vector<double> impulseResponse(const OutputAmplifier &amplifier, double rate) {
    std::vector<double> input(samplesFor(rate, 2.0), 0.0);
    input[0] = kImpulseVolts;
    OutputAmplifier::State state{};
    return run(amplifier, state, input);
}

// Magnitude and phase at the simulation's own C4.
void checkResponse(const Reference &reference, double rate) {
    INFO("R22 " << reference.r22Ohms << ", sample rate " << rate);
    const std::vector<double> out =
        impulseResponse(*makeAmplifier(reference.r22Ohms, rate, kC4Farads), rate);
    const auto responseAt = [&](double hz) { return correlate(out, 0, hz / rate) / kImpulseVolts; };
    const double gainDb = gainToDb(std::abs(responseAt(1000.0)));
    CHECK_THAT(gainDb, WithinAbs(reference.gainDb, kResponseToleranceDb));
    for (const ResponseReference &point : reference.response) {
        const std::complex<double> response = responseAt(point.hz);
        const double relativeDb = gainToDb(std::abs(response)) - gainDb;
        const double degrees = std::arg(response) * 180.0 / std::numbers::pi;
        INFO(point.hz << " Hz: " << relativeDb << " dB re 1 kHz, " << degrees
                      << " degrees; expected " << point.relativeDb << " dB, " << point.degrees);
        CHECK_THAT(relativeDb, WithinAbs(point.relativeDb, kResponseToleranceDb));
        if (point.hz <= kPhaseLimitHz)
            CHECK_THAT(degrees, WithinAbs(point.degrees, kPhaseToleranceDegrees));
    }
}

} // namespace

TEST_CASE("la_aa_amp: gain and response, 88.2 kHz and up", "[gate][simulated][response]") {
    for (const Reference &reference : kReferences)
        for (const double rate : {88200.0, 96000.0, 176400.0, 192000.0})
            checkResponse(reference, rate);
}

// The same limits. Separate, because only without oversampling do the corners of C4 and of the
// second stage lie above half the sample rate.
TEST_CASE("la_aa_amp: gain and response, 44.1 and 48 kHz", "[gate][simulated][response]") {
    for (const Reference &reference : kReferences)
        for (const double rate : {44100.0, 48000.0})
            checkResponse(reference, rate);
}

TEST_CASE("la_aa_amp: C4 lifts the treble by the simulated amount", "[gate][simulated][response]") {
    constexpr double rate = 96000.0;
    const auto treble = [&](const TrimmerReference &point, double c4Farads) {
        const std::vector<double> out =
            impulseResponse(*makeAmplifier(point.r22Ohms, rate, c4Farads), rate);
        return gainToDb(std::abs(correlate(out, 0, point.hz / rate)) /
                        std::abs(correlate(out, 0, 1000.0 / rate)));
    };
    for (const TrimmerReference &point : kTrimmer) {
        const double at150Db = treble(point, kC4Farads);
        const double at230Db = treble(point, kShippedC4Farads);
        INFO("R22 " << point.r22Ohms << ", " << point.hz << " Hz: " << at150Db << " dB at 150 pF, "
                    << at230Db << " dB at 230 pF");
        CHECK_THAT(at230Db, WithinAbs(point.at230Db, kResponseToleranceDb));
        CHECK_THAT(at230Db - at150Db,
                   WithinAbs(point.at230Db - point.at150Db, kResponseToleranceDb));
    }
}

TEST_CASE("la_aa_amp: harmonics at 1 kHz", "[gate][simulated][harmonics]") {
    for (const double rate : kSampleRates)
        for (const Reference &reference : kReferences) {
            const auto amplifier = makeAmplifier(reference.r22Ohms, rate);
            for (const HarmonicReference &wanted : reference.gatedHarmonics) {
                const Distortion got =
                    measureAtLevel(*amplifier, reference, rate, wanted.hz, wanted.levelDbm);
                INFO("R22 " << reference.r22Ohms << ", sample rate " << rate << ", "
                            << wanted.levelDbm << " dBm (reached " << got.levelDbm << ")");
                CHECK_THAT(got.levelDbm, WithinAbs(wanted.levelDbm, 0.01));
                CHECK_THAT(gainToDb(got.thdPercent / wanted.thdPercent),
                           WithinAbs(0.0, kHarmonicToleranceDb));
                for (int order = 2; order <= kHighestHarmonic; ++order) {
                    const double wantedDbc = wanted.dbc[static_cast<std::size_t>(order - 2)];
                    const double gotDbc = got.dbc[static_cast<std::size_t>(order)];
                    INFO("H" << order << ": " << gotDbc << " dBc, expected " << wantedDbc);
                    if (wantedDbc > kHarmonicFloorDbc)
                        CHECK_THAT(gotDbc, WithinAbs(wantedDbc, kHarmonicToleranceDb));
                    else
                        CHECK((gotDbc > kAudibleFloorDbc) == (wantedDbc > kAudibleFloorDbc));
                }
            }
        }
}

TEST_CASE("la_aa_amp: level of 1 % distortion", "[gate][simulated][knee]") {
    // spec §5: +18.5 to +21 dBm, the spread of two simulations with different grid-current laws. No
    // bench curve exists, so this range takes the place of a dsp-metrics limit.
    for (const double rate : {48000.0, 96000.0})
        for (const Reference &reference : kReferences) {
            const auto amplifier = makeAmplifier(reference.r22Ohms, rate);
            double low = kZeroDbmPeakVolts * dbToGain(16.0 - reference.gainDb);
            double high = kZeroDbmPeakVolts * dbToGain(26.0 - reference.gainDb);
            INFO("R22 " << reference.r22Ohms << ", sample rate " << rate);
            REQUIRE(measureTone(*amplifier, rate, 1000.0, low).thdPercent < 1.0);
            REQUIRE(measureTone(*amplifier, rate, 1000.0, high).thdPercent > 1.0);
            for (int i = 0; i < 8; ++i) {
                const double middle = 0.5 * (low + high);
                (measureTone(*amplifier, rate, 1000.0, middle).thdPercent < 1.0 ? low : high) =
                    middle;
            }
            const double levelDbm = measureTone(*amplifier, rate, 1000.0, low).levelDbm;
            std::cout << "[la_aa_amp] 1 % THD, " << rate / 1000.0 << " kHz, R22 "
                      << reference.r22Ohms / 1000.0 << "k: " << levelDbm << " dBm (simulated "
                      << reference.onePercentDbm << ", range 18.5 to 21)\n";
            CHECK(levelDbm >= 18.5);
            CHECK(levelDbm <= 21.0);
        }
}

// Never fails on these numbers: a miss at 50 Hz, 5 kHz or above the rated level is a finding for
// the plan, not something to tune away.
TEST_CASE("la_aa_amp: distortion beside the gated points", "[record][simulated]") {
    constexpr double rate = 96000.0;
    for (const Reference &reference : kReferences) {
        const auto amplifier = makeAmplifier(reference.r22Ohms, rate);
        for (const HarmonicReference &wanted : reference.recordedHarmonics)
            printRecord(reference.r22Ohms, wanted,
                        measureAtLevel(*amplifier, reference, rate, wanted.hz, wanted.levelDbm));
    }
}

TEST_CASE("la_aa_amp: exact silence, no memory of earlier signals", "[gate][robustness]") {
    for (const Reference &reference : kReferences)
        for (const double rate : kSampleRates) {
            INFO("R22 " << reference.r22Ohms << ", sample rate " << rate);
            const auto amplifier = makeAmplifier(reference.r22Ohms, rate);
            OutputAmplifier::State state{};
            const std::vector<double> silence(samplesFor(rate, 0.5), 0.0);
            CHECK(largest(run(*amplifier, state, silence)) == 0.0);

            // Rest is exact, so a tone gives the same samples whenever it starts.
            const std::vector<double> input = tone(rate, 440.0, 0.1, 0.1);
            const std::vector<double> late = run(*amplifier, state, input);
            OutputAmplifier::State fresh{};
            CHECK(run(*amplifier, fresh, input) == late);
            state = {};
            CHECK(largest(run(*amplifier, state, silence)) == 0.0);
            CHECK(run(*amplifier, state, input) == late);
        }
}

TEST_CASE("la_aa_amp: the solver never falls back on normal material", "[gate][robustness]") {
    Rng rng(20261213);
    for (const Reference &reference : kReferences)
        for (const double rate : kSampleRates) {
            INFO("R22 " << reference.r22Ohms << ", sample rate " << rate);
            const auto amplifier = makeAmplifier(reference.r22Ohms, rate);
            // Peaks up to the +16 dBm the unit is rated for, +/-3 dB at random.
            const double peak = kZeroDbmPeakVolts * dbToGain(16.0 - reference.gainDb);
            std::vector<double> input;
            for (int section = 0; section < 12; ++section) {
                const double level = peak * dbToGain(rng.uniform(-30.0, 3.0));
                const double low = rng.uniform(30.0, 200.0);
                const double high = rng.uniform(2000.0, 15000.0);
                const std::size_t count = samplesFor(rate, 0.15);
                for (std::size_t i = 0; i < count; ++i) {
                    const double t = static_cast<double>(i) / rate;
                    input.push_back(level * (0.6 * std::sin(2.0 * std::numbers::pi * low * t) +
                                             0.2 * std::sin(2.0 * std::numbers::pi * high * t) +
                                             0.2 * rng.uniform(-1.0, 1.0)));
                }
            }
            OutputAmplifier::State state{};
            CHECK(allFinite(run(*amplifier, state, input)));
            CHECK(state.fallbackCount == 0u);
        }
}

TEST_CASE("la_aa_amp: finite, bounded and back to rest after absurd input", "[gate][robustness]") {
    // The output node cannot leave 0 to 275 V, so it moves at most 172 V from idle: 29 V at the
    // load, doubled for the ring of C5 with T2.
    constexpr double largestPossibleVolts = 58.0;
    // 39 V at the terminals, above +12 dBFS, gives at most 155 V at the wiper, without compression.
    constexpr double plausibleVolts = 155.0;
    Rng rng(20261213);
    for (const Reference &reference : kReferences)
        for (const double rate : {48000.0, 96000.0}) {
            INFO("R22 " << reference.r22Ohms << ", sample rate " << rate);
            const auto amplifier = makeAmplifier(reference.r22Ohms, rate);
            const double tailSeconds = amplifier->tailSeconds();
            REQUIRE(std::isfinite(tailSeconds));
            REQUIRE(tailSeconds > 0.0);
            REQUIRE(tailSeconds < 10.0);

            const std::size_t count = samplesFor(rate, 0.1);
            std::vector<std::vector<double>> inputs(5, std::vector<double>(count, 0.0));
            for (std::size_t i = 0; i < count; ++i) {
                const bool positive = (i * 200 / count) % 2 == 0; // 1 kHz square
                inputs[0][i] = positive ? plausibleVolts : -plausibleVolts;
                inputs[1][i] = plausibleVolts;
                inputs[2][i] = rng.uniform(-1e4, 1e4);
                inputs[3][i] = i % 1000 == 500 ? 1e6 : 0.0;
                inputs[4][i] = i % 2 == 0 ? 1e6 : -1e6;
            }
            // 300 dB of decay, for the 1e6 V inputs.
            const std::vector<double> silence(samplesFor(rate, 2.5 * tailSeconds), 0.0);
            const std::vector<double> after = tone(rate, 1000.0, 0.1, 0.05);
            OutputAmplifier::State fresh{};
            const std::vector<double> wanted = run(*amplifier, fresh, after);
            for (std::size_t kind = 0; kind < inputs.size(); ++kind) {
                INFO("input " << kind);
                OutputAmplifier::State state{};
                const std::vector<double> out = run(*amplifier, state, inputs[kind]);
                CHECK(allFinite(out));
                CHECK(largest(out) <= largestPossibleVolts);
                const std::vector<double> rest = run(*amplifier, state, silence);
                CHECK(allFinite(rest));
                // One cycle of the 5 Hz ring of C5 with T2.
                const auto lastCycle = static_cast<std::ptrdiff_t>(samplesFor(rate, 0.2));
                REQUIRE(static_cast<std::ptrdiff_t>(rest.size()) >= lastCycle);
                CHECK(largest({rest.end() - lastCycle, rest.end()}) <= kRestVolts);
                const std::vector<double> got = run(*amplifier, state, after);
                double difference = 0.0;
                for (std::size_t i = 0; i < got.size(); ++i)
                    difference = std::max(difference, std::abs(got[i] - wanted[i]));
                CHECK(difference <= kRestVolts);
            }
        }
}
