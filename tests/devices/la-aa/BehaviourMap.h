#pragma once

// Published measurements and the conditions they were taken under, for the behaviour-map tests and
// the curve report. Gain reduction is set by measured audio level, never by a meter reading.
//
// Every published value is a reading from a printed plot or table. Stated reading errors: +/-0.1 dB
// and 28 ms per pixel for the one real unit's burst [PAPER-10], +/-1 dB for harmonics [PAPER-11],
// +/-0.3 dB for the factory curve [SVC-3 p8], +/-0.2 dB for the reissue curves [MFR-UA04] and for
// the DIY cell bursts [PAPER-13].
#include "devices/la-aa/LevelingMeter.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace leveling_map {

using namespace leveling_meter;

struct TimePoint {
    double seconds;
    double reductionDb;
};

// Condition B1 [PAPER-10 Fig 4, PAPER-11]: one real unit, 1 kHz at 0 / +12 / 0 dBu, 4 s each. Its
// switch position is not published; COMPRESS is assumed (below 6 dB the modes differ little).
inline constexpr double kRealUnitReductionDb = 3.69;
inline constexpr TimePoint kRealUnitAttack[] = {
    {0.055, 1.42}, {0.083, 1.95}, {0.110, 2.28}, {0.138, 2.52}, {0.166, 2.69}, {0.221, 2.92},
    {0.276, 3.07}, {0.497, 3.35}, {0.800, 3.49}, {1.100, 3.55}, {2.000, 3.64}, {3.900, 3.69}};
inline constexpr TimePoint kRealUnitRelease[] = {
    {0.028, 2.64}, {0.055, 2.41}, {0.083, 2.23}, {0.110, 2.14}, {0.166, 1.88}, {0.221, 1.69},
    {0.303, 1.51}, {0.386, 1.37}, {0.497, 1.20}, {0.745, 0.95}, {0.993, 0.79}, {1.240, 0.68},
    {1.490, 0.59}, {1.990, 0.47}, {2.480, 0.35}, {2.980, 0.32}, {3.900, 0.23}};

struct Harmonic {
    int order;
    double dbc;
};

// Condition B5, the state of B1 during the burst [PAPER-11 Fig 5-3].
inline constexpr Harmonic kRealUnitOddSeries[] = {{3, -31.6},  {5, -44.4},  {7, -53.1},
                                                  {9, -59.3},  {11, -64.3}, {13, -68.8},
                                                  {15, -72.4}, {17, -75.8}, {19, -78.3}};
// The same unit at 0 dBu in release; its gain reduction is not stated [PAPER-11 Fig 5-5].
inline constexpr Harmonic kRealUnitReleaseSeries[] = {
    {2, -63.1},  {3, -46.6},  {5, -64.8},  {7, -75.4},   {9, -83.2},
    {11, -89.6}, {13, -95.2}, {15, -99.9}, {17, -104.7}, {19, -108.0}};

// Conditions B3 and B4: +4 dBu in, 6 dB of reduction, six units [PAPER-12].
inline constexpr double kSixUnitDbu = 4.0;
inline constexpr double kSixUnitReductionDb = 6.0;
inline constexpr double kSixUnitHz[] = {63.0, 125.0, 250.0, 500.0, 1000.0};
inline constexpr double kSixUnitThdPercent[6][5] = {
    {2.71, 2.52, 2.45, 2.44, 2.46}, {3.07, 3.35, 3.61, 3.89, 4.22}, {2.58, 2.09, 1.81, 1.94, 2.12},
    {0.08, 1.37, 1.37, 1.38, 1.39}, {2.06, 1.80, 1.83, 2.04, 2.26}, {1.08, 0.81, 0.75, 0.84, 0.94}};

struct LevelPoint {
    double inputDbm;
    double outputDbm;
};

// Factory limiter curve [SVC-3 p8], 30 dB of gain, one PEAK REDUCTION setting (not published).
inline constexpr LevelPoint kFactoryLimiter[] = {{-35.0, -5.0}, {-30.0, 0.0}, {-25.0, 3.4},
                                                 {-20.0, 5.0},  {-15.0, 5.5}, {-10.0, 5.5},
                                                 {-5.0, 5.5},   {2.5, 5.6}};

// Around the bursts of B6 and B9 the tone has to stay far below threshold, or the release never
// ends.
inline constexpr double kBelowThresholdDbu = -40.0;
inline constexpr double kBurstDbu = 12.0;
inline constexpr double kToneHz = 1000.0;
inline constexpr double kWindowSeconds = 0.002; // two cycles of kToneHz

// Whole cycles of hz in at least 20 ms, so harmonics do not leak into the fundamental.
inline double readingSeconds(double hz) { return std::ceil(0.02 * hz) / hz; }

// PEAK REDUCTION position that gives reductionDb at the end of the last section, to 0.02 marks.
inline double dialForReduction(Settings settings, double rate, double hz,
                               const std::vector<Section> &sections, double reductionDb) {
    const auto endPeak = [&](double dial) {
        settings.peakReduction = dial;
        const auto device = makeDevice(settings, rate);
        const std::vector<float> out = renderTone(*device, rate, hz, sections);
        return tonePeak(out, out.size(), readingSeconds(hz), hz, rate);
    };
    const double target = endPeak(0.0) / dbToGain(reductionDb);
    double low = 0.0;
    double high = 100.0;
    for (int i = 0; i < 13; ++i) {
        const double dial = 0.5 * (low + high);
        (endPeak(dial) > target ? low : high) = dial;
    }
    return 0.5 * (low + high);
}

// Value of an envelope from reductionEnvelopeDb at a time from its start; a window's value belongs
// to its middle.
inline double envelopeAt(const std::vector<double> &envelope, double seconds) {
    const double position = seconds / kWindowSeconds - 0.5;
    const auto index = static_cast<std::size_t>(position);
    const double fraction = position - static_cast<double>(index);
    return envelope[index] + fraction * (envelope[index + 1] - envelope[index]);
}

// Seconds from `from` until the envelope first reaches reductionDb, upwards or downwards. NaN,
// which fails every comparison, if it never does.
inline double secondsUntil(const std::vector<double> &envelope, double from, double reductionDb,
                           bool rising) {
    const auto start = static_cast<std::size_t>(std::lround(from / kWindowSeconds));
    for (std::size_t i = start; i < envelope.size(); ++i)
        if (rising ? envelope[i] >= reductionDb : envelope[i] <= reductionDb)
            return (static_cast<double>(i) + 0.5) * kWindowSeconds - from;
    return std::numeric_limits<double>::quiet_NaN();
}

// Gain reduction at every sample of `seconds` from `from`, over the last cycle of the tone and
// never over anything before `from`. For attacks shorter than the windows of an envelope.
inline std::vector<double> fineReductionDb(const TonePair &pair, double rate, double from,
                                           double seconds) {
    const std::size_t cycle = samplesFor(rate, 1.0 / kToneHz);
    const std::size_t start = samplesFor(rate, from);
    const std::size_t count = samplesFor(rate, seconds);
    double cross = 0.0;
    double power = 0.0;
    const auto add = [&](std::size_t i, double sign) {
        const double open = pair.open[start + i];
        cross += sign * open * static_cast<double>(pair.reduced[start + i]);
        power += sign * open * open;
    };
    std::vector<double> reduction;
    for (std::size_t i = 0; i < count; ++i) {
        add(i, 1.0);
        if (i >= cycle)
            add(i - cycle, -1.0);
        reduction.push_back(cross > 0.0 ? gainToDb(power / cross) : 0.0);
    }
    return reduction;
}

// Seconds from `from` until the gain reduction first reaches reductionDb, to one sample; NaN if it
// never does within `seconds`.
inline double attackSeconds(const TonePair &pair, double rate, double from, double seconds,
                            double reductionDb) {
    const std::vector<double> reduction = fineReductionDb(pair, rate, from, seconds);
    for (std::size_t i = 0; i < reduction.size(); ++i)
        if (reduction[i] >= reductionDb)
            return static_cast<double>(i + 1) / rate;
    return std::numeric_limits<double>::quiet_NaN();
}

struct BurstRun {
    double dial;
    std::vector<double> envelope;
};

inline constexpr double kRealUnitLead = 4.0;
inline constexpr double kRealUnitBurst = 4.0;

inline double realUnitDial(double rate) {
    return dialForReduction({}, rate, kToneHz,
                            {{peakForDbu(0.0), kRealUnitLead}, {peakForDbu(12.0), kRealUnitBurst}},
                            kRealUnitReductionDb);
}

inline BurstRun runRealUnitBurst(double rate) {
    const double dial = realUnitDial(rate);
    return {dial, reductionEnvelopeDb({.peakReduction = dial}, rate, kToneHz,
                                      {{peakForDbu(0.0), kRealUnitLead},
                                       {peakForDbu(12.0), kRealUnitBurst},
                                       {peakForDbu(0.0), 4.1}},
                                      kWindowSeconds)};
}

// Condition B6 [PAPER-13 Figs 6.29, 6.30]: two 1 s bursts with a pause, 6 dB at the end of the
// first.
inline constexpr double kPairLead = 0.5;
inline constexpr double kPairBurst = 1.0;

inline double burstPairDial(double rate) {
    return dialForReduction(
        {}, rate, kToneHz,
        {{peakForDbu(kBelowThresholdDbu), kPairLead}, {peakForDbu(kBurstDbu), kPairBurst}}, 6.0);
}

inline TonePair runBurstPair(double rate, double dial, double pauseSeconds) {
    const Section quiet{peakForDbu(kBelowThresholdDbu), pauseSeconds};
    const Section burst{peakForDbu(kBurstDbu), kPairBurst};
    return renderPair({.peakReduction = dial}, rate, kToneHz,
                      {{quiet.peak, kPairLead}, burst, quiet, burst});
}

// Condition B9 [PAPER-13 Table 6.6, Fig 6.18]: one burst of 5, 1 or 0.3 s, 23 dB after 5 s.
inline constexpr double kDeepLead = 0.5;

inline double deepBurstDial(double rate) {
    return dialForReduction(
        {}, rate, kToneHz,
        {{peakForDbu(kBelowThresholdDbu), kDeepLead}, {peakForDbu(kBurstDbu), 5.0}}, 23.0);
}

inline std::vector<double> runDeepBurst(double rate, double dial, double burstSeconds) {
    return reductionEnvelopeDb({.peakReduction = dial}, rate, kToneHz,
                               {{peakForDbu(kBelowThresholdDbu), kDeepLead},
                                {peakForDbu(kBurstDbu), burstSeconds},
                                {peakForDbu(kBelowThresholdDbu), 10.0}},
                               kWindowSeconds);
}

inline constexpr int kHighestHarmonic = 19;

struct Distortion {
    double thdPercent = 0.0;
    std::array<double, kHighestHarmonic + 1> dbc{}; // by harmonic order, from 2
};

// H2 to H19 over the last `seconds` before `end`; hz * seconds must be an integer.
inline Distortion distortionOf(const std::vector<float> &samples, std::size_t end, double seconds,
                               double hz, double rate) {
    const double fundamental = tonePeak(samples, end, seconds, hz, rate);
    Distortion result;
    double squares = 0.0;
    for (int order = 2; order <= kHighestHarmonic; ++order) {
        const double ratio = tonePeak(samples, end, seconds, order * hz, rate) / fundamental;
        result.dbc[static_cast<std::size_t>(order)] = gainToDb(ratio + 1e-15);
        squares += ratio * ratio;
    }
    result.thdPercent = 100.0 * std::sqrt(squares);
    return result;
}

// Distortion of a settled tone after PEAK REDUCTION was set for reductionDb at that tone.
inline Distortion distortionAtReduction(double rate, double hz, double inputDbu,
                                        double reductionDb) {
    const std::vector<Section> tone = {{peakForDbu(inputDbu), 5.0}};
    const double dial = dialForReduction({}, rate, hz, tone, reductionDb);
    const auto device = makeDevice({.peakReduction = dial}, rate);
    const std::vector<float> out = renderTone(*device, rate, hz, tone);
    return distortionOf(out, out.size(), 1.0, hz, rate);
}

struct RatioPoint {
    double inputDbm;    // middle of the input step
    double reductionDb; // middle of the step
    double outputSlope; // output change per dB of input; the local ratio is 1 / outputSlope
};

// Local slopes from a rising staircase of settled levels.
inline std::vector<RatioPoint> localSlopes(const Settings &settings, double rate, double hz,
                                           const std::vector<double> &inputDbm) {
    const std::vector<double> reduction =
        staircaseReductionDb(settings, rate, hz, peaksForDbm(inputDbm), 5.0);
    std::vector<RatioPoint> points;
    for (std::size_t i = 1; i < inputDbm.size(); ++i) {
        const double inputStep = inputDbm[i] - inputDbm[i - 1];
        points.push_back({0.5 * (inputDbm[i] + inputDbm[i - 1]),
                          0.5 * (reduction[i] + reduction[i - 1]),
                          1.0 - (reduction[i] - reduction[i - 1]) / inputStep});
    }
    return points;
}

} // namespace leveling_map
