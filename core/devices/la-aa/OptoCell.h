#pragma once

namespace analog::la_aa {

// Spec §4 P1 and S2: the light panel and the cell it shines on.
//   panel volts -> charge that moves inside the panel -> light -> carriers and three traps
// The panel lights only while its charge moves, and it moves against the drive. So low frequencies
// give less light, both half-cycles end up equally bright although V4 swings further one way, and
// the light has a ripple at twice the signal frequency, which the cell follows at the full rate.
// The carriers make the conductance. They fill the traps, which hand them back: the cell's memory.
// The fast trap follows the carriers without delay; the other two take time.
class OptoCell {
  public:
    struct State {
        double panelCharge = 0.0;  // volts; up to the light threshold of it outlasts a sound
        double chargeToMove = 0.0; // volts; the second half of the last sample's step
        double carrierSiemens = 0.0;
        double middleTrapFill = 0.0; // 0 to 1
        double slowTrapFill = 0.0;   // 0 to 1
    };

    // sampleRate in [44100, 3072000].
    void prepare(double sampleRate) noexcept;

    // Conductance for the InputAttenuator; the dark value for a State{}.
    [[nodiscard]] double siemens(const State &state) const noexcept;

    void processSample(State &state, double panelVolts) const noexcept;

    // 120 dB decay of the slowest mode of a nearly empty cell in the dark. Leaves out panelCharge,
    // which has no decay of its own.
    [[nodiscard]] static double settleSeconds() noexcept;

  private:
    // Per sample: the share of a trap that empties, and the filling per siemens of carriers.
    struct TrapStep {
        double empty = 0.0;
        double fill = 0.0;
    };

    [[nodiscard]] static double nextFill(double fill, const TrapStep &step,
                                         double carrierSiemens) noexcept;

    double halfChargeStep_ = 0.0;
    double lightStep_ = 0.0;
    TrapStep middleTrapStep_{};
    TrapStep slowTrapStep_{};
};

} // namespace analog::la_aa
