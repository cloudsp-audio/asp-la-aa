#pragma once

#include "components/math/DoublePair.h"
#include "devices/la-aa/LevelingAmpValues.h"

#include <array>
#include <cstddef>

namespace analog::la_aa {

// Spec §4 P1 and S2: the light panel and the cell it shines on.
//   panel volts -> light above a soft threshold -> carriers and two traps
// Both half-cycles light the panel, so the light has a ripple at twice the signal frequency; the
// carriers are slow enough to smooth most of it. They make the conductance, and fill the traps,
// which hand them back: the cell's memory.
class OptoCell {
  public:
    struct State {
        double carrierSiemens = 0.0;
        double middleTrapFill = 0.0; // 0 to 1
        double slowTrapFill = 0.0;   // 0 to 1
    };

    // sampleRate in [44100, 12288000].
    void prepare(double sampleRate) noexcept;

    // Conductance for the InputAttenuator; the dark value for a State{}.
    [[nodiscard]] double siemens(const State &state) const noexcept {
        return values::darkSiemens + state.carrierSiemens;
    }

    void processSample(State &state, double panelVolts) const noexcept;

    // Largest swing of V4 for this cell: more while the slow trap fills, so that an onset is not
    // starved of light.
    [[nodiscard]] static double driverSwingVolts(const State &state) noexcept {
        return values::v4SwingVolts * (1.0 + values::v4OnsetReserve * (1.0 - state.slowTrapFill));
    }

    // 120 dB decay of the slowest mode of a nearly empty cell in the dark.
    [[nodiscard]] static double settleSeconds() noexcept;

  private:
    // The light law from 0 V to past V0 + 16 s, in steps of s / 8, where s is lightKneeVolts.
    struct LightPoint {
        double overVolts = 0.0;
        double rise = 0.0; // slope times one step
    };
    static constexpr int lightStepsPerKnee = 8;
    static constexpr std::size_t lightIntervals = 204;
    using LightTable = std::array<LightPoint, lightIntervals + 1>;

    // The same for every instance, so the first one builds it for the process; read-only after.
    [[nodiscard]] static const LightTable &sharedLightTable() noexcept;
    [[nodiscard]] static LightTable buildLightTable() noexcept;
    [[nodiscard]] double voltsOverThreshold(double panelVolts) const noexcept;

    // Per sample: the share of a trap that empties, and the filling per siemens of carriers.
    struct TrapStep {
        double empty = 0.0;
        double fill = 0.0;
    };

    // The middle trap on the left, the slow one on the right.
    [[nodiscard]] analog::math::DoublePair nextTrapFills(const State &state) const noexcept;

    const LightTable *lightTable_ = &sharedLightTable();
    double cellStep_ = 0.0;
    TrapStep middleTrapStep_{};
    TrapStep slowTrapStep_{};
};

} // namespace analog::la_aa
