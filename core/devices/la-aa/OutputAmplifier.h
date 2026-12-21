#pragma once

#include "devices/la-aa/AmplifierCurve.h"
#include "devices/la-aa/AmplifierValues.h"

#include <array>
#include <cstdint>

namespace analog::la_aa {

// Spec §4 S3 to S5: from the GAIN wiper to the load.
//   a limiter, not in the circuit -> treble section (C4 and the grid-plate capacitance of the
//   second stage)
//   -> the amplifier's curve and C1, inside the feedback loop -> C5 -> T2 -> load
// Voltages are deviations from idle, so silence gives exactly 0. Grid current charges C2
// during loud signals, which shifts the bias for some tens of milliseconds. Not modeled: the same
// at C1 and C3, the saturation of T2 and its treble loss.
class OutputAmplifier {
  public:
    static constexpr int maxIterations = 16;

    struct State {
        double treble1 = 0.0;
        double treble2 = 0.0;
        double c1Volts = 0.0;
        double c2ShiftVolts = 0.0; // C2's charge beyond idle
        double c5Volts = 0.0;
        double inductorAmps = 0.0;
        // The last solved point, where the next sample's solver starts. All 0 is idle.
        double lastCurveVolts = 0.0; // the curve's input
        double lastOutputVolts = 0.0;
        double lastSlopeOverIdle = 0.0;
        double lastGuessScaleOverIdle = 0.0; // 1 / the start guess's denominator, minus idle
        std::uint64_t fallbackCount = 0;     // samples where the solver ran out of iterations
        bool operator==(const State &) const = default;
    };

    // r22Ohms in [20e3, 100e3], sampleRate in [44100, 12288000], loadOhms in [600, 100e3], c4Farads
    // in [50e-12, 380e-12]. Not for the audio thread. False if a value is outside its range or the
    // circuit could not be solved.
    [[nodiscard]] bool prepare(double r22Ohms, double sampleRate,
                               double loadOhms = amplifier_values::loadOhms,
                               double c4Farads = amplifier_values::c4Farads) noexcept;

    // Returns the voltage across the load.
    [[nodiscard]] double processSample(State &state, double wiperVolts) const noexcept;
    // Two channels in lockstep, each bit-identical to processSample().
    [[nodiscard]] std::array<double, 2> processPair(State &left, State &right,
                                                    double leftWiperVolts,
                                                    double rightWiperVolts) const noexcept;

    // Time in which the output decays by 120 dB, also after grid current has charged C2 (about 4
    // s).
    [[nodiscard]] double tailSeconds() const noexcept { return tailSeconds_; }
    // The same at normal levels, without grid current: C5 with T2, or C1.
    [[nodiscard]] double normalTailSeconds() const noexcept { return normalTailSeconds_; }

    [[nodiscard]] const AmplifierCurve &curve() const noexcept { return curve_; }

  private:
    void prepareTreble(double loopGain, double r22Ohms, double c4Farads,
                       double sampleRate) noexcept;
    [[nodiscard]] double applyTreble(State &state, double volts) const noexcept;

    // One channel's sample while the solver looks for the output node voltage e with
    // e nodeLoad_ + sourceVolts = curve(gridVolts - feedback_ e).
    struct Lane {
        double gridVolts;
        double historyAmps;
        double sourceVolts;
        AmplifierCurve::Slice slice;
        double low; // the bracket around the root
        double high;
        double node;
        double lastError;
        ShiftedCurvePoint point; // the last evaluation, and where it was taken
        double pointCurveVolts;
        AmplifierCurve::GridSpot pointSpot;
    };

    [[nodiscard]] Lane beginLane(State &state, double wiperVolts) const noexcept;
    // One solver step; true once it has converged.
    [[nodiscard]] bool stepLane(Lane &lane) const noexcept;
    [[nodiscard]] double finishLane(State &state, const Lane &lane) const noexcept;

    AmplifierCurve curve_;
    double lowestCurveVolts_ = 0.0;
    double highestCurveVolts_ = 0.0;
    double idleSlope_ = 0.0;
    double lastStepVolts_ = 0.0;

    double trebleB0_ = 0.0;
    double trebleB1_ = 0.0;
    double trebleA1_ = 0.0;
    double trebleA2_ = 0.0;

    double c1Share_ = 0.0; // C1's voltage change reaches the grid only in part within one sample
    double c1Step_ = 0.0;
    double c2VoltsPerAmp_ = 0.0;
    double feedback_ = 0.0;
    double outputOhms_ = 0.0;
    double nodeLoad_ = 0.0;
    double perNodeLoad_ = 0.0;
    double idleGuessScale_ = 0.0; // 1 / (nodeLoad_ + idleSlope_ feedback_)

    double branchSiemens_ = 0.0; // C5, T2 and the load, seen from the output node
    double windingOhms_ = 0.0;   // T2 inductance and the load in parallel
    double c5Step_ = 0.0;
    double inductorStep_ = 0.0;
    double terminalShare_ = 0.0; // load volts over winding volts, drive divided out
    double tailSeconds_ = 0.0;
    double normalTailSeconds_ = 0.0;
};

} // namespace analog::la_aa
