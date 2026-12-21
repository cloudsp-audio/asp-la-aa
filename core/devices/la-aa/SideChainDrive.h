#pragma once

#include "components/math/DoublePair.h"
#include "components/math/SquareMatrix.h"
#include "components/network/SeriesRlcBranch.h"
#include "devices/la-aa/CapacitorBranchPair.h"
#include "devices/la-aa/LevelingAmpValues.h"

#include <cstddef>

namespace analog::la_aa {

// Spec §4 P1: from the PEAK REDUCTION wiper to the light panel.
//   V3 with R31, C8 and R33 -> C9 -> R37 with C12 across it -> node S (R3, C6 + R30)
//   -> V4, a straight line with a stop at each end -> C11 -> panel (R8, panel capacitance)
// The swing limit of V4's plate sets the ceiling on gain reduction. Voltages are deviations from
// idle, so silence gives exactly 0. Not modeled: V4's bias shift, screen sag and grid current.
class SideChainDrive {
  public:
    struct State {
        CapacitorState c8;
        CapacitorState c9;
        CapacitorState c12;
        CapacitorState bassLift; // C6 and R30
        double plateVolts = 0.0;
        double lowPassVolts = 0.0; // panel without R8
        double slowVolts = 0.0;    // what R8 takes from it
        bool operator==(const State &) const = default;
    };

    // sampleRate in [44100, 12288000].
    void prepare(double sampleRate) noexcept;

    // R37, 0 (flat) to 1e6 ohm. Real-time safe; inverts a 4 x 4 matrix.
    void setHfSidechainOhms(double r37Ohms) noexcept;

    // Returns the panel voltage. r3Share, 0 to 1, is the part of node S that reaches V4, and
    // swingVolts the farthest V4's plate gets from idle.
    [[nodiscard]] double processSample(State &state, double wiperVolts, double r3Share = 1.0,
                                       double swingVolts = values::v4SwingVolts) const noexcept {
        State unused;
        return leftOf(
            processPair(state, unused, analog::math::pairOf(wiperVolts, 0.0), r3Share, swingVolts));
    }
    // Two channels at once, each bit-identical to processSample().
    [[nodiscard]] analog::math::DoublePair processPair(State &left, State &right,
                                                       analog::math::DoublePair wiperVolts,
                                                       double r3Share,
                                                       double swingVolts) const noexcept;

  private:
    enum Node : std::size_t { cathode, plate, afterC9, nodeS };

    static constexpr double v3GridSiemens = values::v3AmplificationFactor / values::v3PlateOhms;

    void preparePanel(double samplePeriod) noexcept;
    [[nodiscard]] analog::math::DoublePair
    panelVolts(State &left, State &right, analog::math::DoublePair plateVolts) const noexcept;

    analog::network::SeriesRlcCompanion c8_{};
    analog::network::SeriesRlcCompanion c9_{};
    analog::network::SeriesRlcCompanion c12_{};
    analog::network::SeriesRlcCompanion bassLift_{};
    analog::math::SquareMatrix<4> nodeOhms_{}; // inverse of the V3 network's conductance matrix
    double lowPassNew_ = 0.0;
    double lowPassOld_ = 0.0;
    double lowPassPole_ = 0.0;
    double highPassShare_ = 0.0;
    double r37Ohms_ = 0.0;
};

// Runs for every sample, so it is here for inlining.
inline analog::math::DoublePair SideChainDrive::processPair(State &left, State &right,
                                                            analog::math::DoublePair wiperVolts,
                                                            double r3Share,
                                                            double swingVolts) const noexcept {
    using analog::math::DoublePair;
    using analog::math::splat;
    const CapacitorBranchPair c8(c8_, left.c8, right.c8);
    const CapacitorBranchPair c9(c9_, left.c9, right.c9);
    const CapacitorBranchPair c12(c12_, left.c12, right.c12);
    const CapacitorBranchPair bassLift(bassLift_, left.bassLift, right.bassLift);

    const DoublePair gridAmps = splat(v3GridSiemens) * wiperVolts;
    const DoublePair c9Amps = c9.historyAmps();
    const DoublePair c12Amps = c12.historyAmps();
    const DoublePair cathodeAmps = gridAmps + c8.historyAmps();
    const DoublePair plateAmps = c9Amps - gridAmps;
    const DoublePair afterC9Amps = c12Amps - c9Amps;
    const DoublePair nodeSAmps = bassLift.historyAmps() - c12Amps;
    const auto voltsAt = [&](Node node) {
        const auto &ohms = nodeOhms_[node];
        return splat(ohms[cathode]) * cathodeAmps + splat(ohms[plate]) * plateAmps +
               splat(ohms[afterC9]) * afterC9Amps + splat(ohms[nodeS]) * nodeSAmps;
    };
    const DoublePair afterC9Volts = voltsAt(afterC9);
    const DoublePair nodeSVolts = voltsAt(nodeS);

    c8.advance(left.c8, right.c8, voltsAt(cathode));
    c9.advance(left.c9, right.c9, voltsAt(plate) - afterC9Volts);
    c12.advance(left.c12, right.c12, afterC9Volts - nodeSVolts);
    bassLift.advance(left.bassLift, right.bassLift, nodeSVolts);

    // V4 is straight up to the end of its swing. This stop sets the ceiling on gain reduction.
    return panelVolts(left, right,
                      clampPair(splat(values::v4Gain * r3Share) * nodeSVolts, splat(-swingVolts),
                                splat(swingVolts)));
}

inline analog::math::DoublePair
SideChainDrive::panelVolts(State &left, State &right,
                           analog::math::DoublePair plateVolts) const noexcept {
    using analog::math::DoublePair;
    using analog::math::pairOf;
    using analog::math::splat;
    const DoublePair lowPass = splat(lowPassNew_) * plateVolts +
                               splat(lowPassOld_) * pairOf(left.plateVolts, right.plateVolts) +
                               splat(lowPassPole_) * pairOf(left.lowPassVolts, right.lowPassVolts);
    const DoublePair slowBefore = pairOf(left.slowVolts, right.slowVolts);
    const DoublePair rise = splat(highPassShare_) * (lowPass - slowBefore);
    const DoublePair slow = slowBefore + rise;
    const DoublePair slowAfter = slow + rise;
    left.plateVolts = leftOf(plateVolts);
    right.plateVolts = rightOf(plateVolts);
    left.lowPassVolts = leftOf(lowPass);
    right.lowPassVolts = rightOf(lowPass);
    left.slowVolts = leftOf(slowAfter);
    right.slowVolts = rightOf(slowAfter);
    return lowPass - slow;
}

} // namespace analog::la_aa
