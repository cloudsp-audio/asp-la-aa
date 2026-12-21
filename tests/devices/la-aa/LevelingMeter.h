#pragma once

// Drives the leveling amplifier with steady tones and reads levels back. Gain reduction is always
// the level at PEAK REDUCTION 0 over the level at the setting under test, same signal and GAIN.
#include "common/SpectrumAnalysis.h"
#include "devices/la-aa/LevelingAmp.h"
#include "signals/TestSignals.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <vector>

namespace leveling_meter {

using analog::la_aa::LevelingAmp;
using analog::la_aa::LevelingAmpConfig;
using analog_test::dbToGain;
using analog_test::gainToDb;
using analog_test::samplesFor;

// A sample value of 1.0 in volts at the terminals, from the device itself.
inline constexpr double kFullScaleVolts = LevelingAmpConfig{}.fullScaleVolts;

// The line the published figures belong to: 600 ohm in front of the unit and 600 ohm behind it
// [SVC-1]. The device's defaults are a modern line.
inline constexpr double kGeneratorOhms = 600.0;
inline constexpr double kRatedLoadOhms = 600.0;
constexpr LevelingAmpConfig ratedLine() {
    LevelingAmpConfig config;
    config.generatorOhms = kGeneratorOhms;
    config.loadOhms = kRatedLoadOhms;
    return config;
}

// Input resistance with the cell dark: 59 ohm winding + 43.2k load / 10^2 [calc, spec §4 S1, S2].
inline constexpr double kDarkInputOhms = 491.0;
// PEAK REDUCTION for the factory limiter curve. Its setting is not published; fully up is ASSUMED.
inline constexpr double kFactoryDial = 100.0;

// 0 dBu = 0.7746 V rms at the terminals.
inline double peakForDbu(double dbu) {
    return 0.7746 * std::numbers::sqrt2 * dbToGain(dbu) / kFullScaleVolts;
}

// Published curves are in dBm from a matched line; the unit loads it a little more (-0.92 dB).
inline double peakForDbm(double dbm) {
    return peakForDbu(dbm) * 2.0 * kDarkInputOhms / (kDarkInputOhms + kGeneratorOhms);
}

// Into 600 ohm 0 dBm is also 0.7746 V rms.
inline double outputDbm(double peak) { return gainToDb(peak / peakForDbu(0.0)); }

inline std::vector<double> levelRange(double from, double to, double step) {
    std::vector<double> levels;
    for (double level = from; level <= to + 1e-9; level += step)
        levels.push_back(level);
    return levels;
}

inline std::vector<double> peaksForDbm(const std::vector<double> &levels) {
    std::vector<double> peaks;
    for (const double level : levels)
        peaks.push_back(peakForDbm(level));
    return peaks;
}

struct Settings {
    double peakReduction = 0.0;
    bool limit = false;
    double gain = 30.0; // the uncompressed reference run stays below the amplifier's knee
    double sidechainHf = 0.0;
    LevelingAmpConfig line = ratedLine(); // LevelingAmpConfig{} is the line of the plugin
};

// The dials are set before prepare(), so the device starts at these values
// without smoothing.
inline std::unique_ptr<LevelingAmp> makeDevice(const Settings &settings, double rate) {
    auto device = std::make_unique<LevelingAmp>(settings.line);
    device->setParameter("peak_reduction", settings.peakReduction);
    device->setParameter("mode", settings.limit ? 1.0 : 0.0);
    device->setParameter("gain", settings.gain);
    device->setParameter("sidechain_hf", settings.sidechainHf);
    device->prepare(rate, 512, 1);
    return device;
}

struct Section {
    double peak;
    double seconds;
};

// One phase-continuous tone through all sections.
inline std::vector<float> renderTone(LevelingAmp &device, double rate, double hz,
                                     const std::vector<Section> &sections) {
    constexpr std::size_t block = 512;
    const double step = 2.0 * std::numbers::pi * hz / rate;
    std::vector<float> samples;
    for (const Section &section : sections) {
        const std::size_t end = samples.size() + samplesFor(rate, section.seconds);
        while (samples.size() < end)
            samples.push_back(static_cast<float>(
                section.peak * std::sin(step * static_cast<double>(samples.size()))));
    }
    for (std::size_t done = 0; done < samples.size(); done += block) {
        float *channel = samples.data() + done;
        device.process(&channel, 1, static_cast<int>(std::min(block, samples.size() - done)));
    }
    return samples;
}

// Peak of the component at hz over [end - seconds, end).
inline double tonePeak(const std::vector<float> &samples, std::size_t end, double seconds,
                       double hz, double rate) {
    const std::size_t count = samplesFor(rate, seconds);
    return analog_test::fitSine(samples.data(), end - count, count, hz / rate).amplitude;
}

// Output peak at the end of every step of a staircase of input peaks, in one run from rest.
inline std::vector<double> staircasePeaks(const Settings &settings, double rate, double hz,
                                          const std::vector<double> &inputPeaks,
                                          double holdSeconds) {
    std::vector<Section> sections;
    for (const double peak : inputPeaks)
        sections.push_back({peak, holdSeconds});
    const auto device = makeDevice(settings, rate);
    const std::vector<float> out = renderTone(*device, rate, hz, sections);
    std::vector<double> peaks;
    for (std::size_t i = 1; i <= inputPeaks.size(); ++i)
        peaks.push_back(tonePeak(out, i * samplesFor(rate, holdSeconds), 0.2, hz, rate));
    return peaks;
}

inline std::vector<double> staircaseReductionDb(Settings settings, double rate, double hz,
                                                const std::vector<double> &inputPeaks,
                                                double holdSeconds) {
    const std::vector<double> reduced = staircasePeaks(settings, rate, hz, inputPeaks, holdSeconds);
    settings.peakReduction = 0.0;
    // Without compression only the coupling capacitors have to settle.
    const std::vector<double> open = staircasePeaks(settings, rate, hz, inputPeaks, 0.6);
    std::vector<double> reduction;
    for (std::size_t i = 0; i < open.size(); ++i)
        reduction.push_back(gainToDb(open[i] / reduced[i]));
    return reduction;
}

inline double settledReductionDb(const Settings &settings, double rate, double hz,
                                 double inputPeak) {
    return staircaseReductionDb(settings, rate, hz, {inputPeak}, 5.0).front();
}

// The same tone at PEAK REDUCTION 0 and at the setting under test.
struct TonePair {
    std::vector<float> open;
    std::vector<float> reduced;
};

inline TonePair renderPair(Settings settings, double rate, double hz,
                           const std::vector<Section> &sections) {
    const auto reducedDevice = makeDevice(settings, rate);
    settings.peakReduction = 0.0;
    const auto openDevice = makeDevice(settings, rate);
    return {renderTone(*openDevice, rate, hz, sections),
            renderTone(*reducedDevice, rate, hz, sections)};
}

// Gain reduction per window of whole cycles: hz * windowSeconds must be an integer.
inline std::vector<double> envelopeDb(const TonePair &pair, double rate, double hz,
                                      double windowSeconds) {
    const std::size_t window = samplesFor(rate, windowSeconds);
    std::vector<double> envelope;
    for (std::size_t end = window; end <= pair.reduced.size(); end += window)
        envelope.push_back(gainToDb(tonePeak(pair.open, end, windowSeconds, hz, rate) /
                                    tonePeak(pair.reduced, end, windowSeconds, hz, rate)));
    return envelope;
}

inline std::vector<double> reductionEnvelopeDb(const Settings &settings, double rate, double hz,
                                               const std::vector<Section> &sections,
                                               double windowSeconds) {
    return envelopeDb(renderPair(settings, rate, hz, sections), rate, hz, windowSeconds);
}

// Seconds after envelope index `from` until 63 % of the change towards `target` is done.
inline double secondsTo63Percent(const std::vector<double> &envelope, std::size_t from,
                                 double target, double windowSeconds) {
    const double start = envelope[from];
    std::size_t i = from + 1;
    while (i < envelope.size() && std::abs(envelope[i] - start) < 0.63 * std::abs(target - start))
        ++i;
    return static_cast<double>(i - from) * windowSeconds;
}

} // namespace leveling_meter
