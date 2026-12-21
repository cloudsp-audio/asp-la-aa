#pragma once

#include "components/math/DoublePair.h"
#include "components/network/SeriesRlcBranch.h"
#include "devices/la-aa/CapacitorBranchPair.h"
#include "devices/la-aa/LevelingAmpValues.h"

namespace analog::la_aa {

template <typename Value> struct AttenuatorNodes {
    Value secondary; // node A, across the T1 secondary
    Value tap;       // node B, drives the side-chain
    Value cell;      // node C, across the T4 cell and the GAIN control
};
using AttenuatorVolts = AttenuatorNodes<double>;
using AttenuatorPairVolts = AttenuatorNodes<analog::math::DoublePair>;

// Spec §4 S1 and S2 as one network, because the cell loads the transformer:
//   generator, T1, R5 -> node A -> R6 -> node B (R2) -> R7 -> node C (R1, cell)
// Solved once per sample without delay. The conductance of the cell is the caller's. Only the
// voltage towards GAIN gets the cell's bend; the side-chain's tap does not.
class InputAttenuator {
  public:
    struct State {
        double magnetizingAmps = 0.0;
        double magnetizingVolts = 0.0;
        CapacitorState winding;
        bool operator==(const State &) const = default;
    };

    // generatorOhms in [0, 100000], sampleRate in [44100, 12288000].
    void prepare(double generatorOhms, double sampleRate) noexcept;

    // What node C sees of the circuit with the cell at its small-signal conductance. The same for
    // every channel that shares the cell.
    struct CellFeed {
        double feedSiemens; // R7 and node B's Thevenin resistance
        double nodeOhms;
        double cellShare; // cellSiemens * nodeOhms
    };

    // cellSiemens >= 0. r7Ohms is 0 in COMPRESS, values::r7Ohms in LIMIT.
    [[nodiscard]] CellFeed feedFor(double cellSiemens, double r7Ohms) const noexcept;

    // lineVolts is the voltage at the input terminals with the cell dark; the generator EMF is
    // derived from it.
    [[nodiscard]] AttenuatorVolts processSample(State &state, double lineVolts,
                                                const CellFeed &feed) const noexcept {
        State unused;
        const AttenuatorPairVolts volts =
            processPair(state, unused, analog::math::pairOf(lineVolts, 0.0), feed);
        return {leftOf(volts.secondary), leftOf(volts.tap), leftOf(volts.cell)};
    }
    [[nodiscard]] AttenuatorVolts processSample(State &state, double lineVolts, double cellSiemens,
                                                double r7Ohms) const noexcept {
        return processSample(state, lineVolts, feedFor(cellSiemens, r7Ohms));
    }

    // Two channels at once, each bit-identical to processSample().
    [[nodiscard]] AttenuatorPairVolts processPair(State &left, State &right,
                                                  analog::math::DoublePair lineVolts,
                                                  const CellFeed &feed) const noexcept;

    // Line volts to cell volts in LIMIT with the cell dark, between the transformer's band edges.
    // By the definition of lineVolts it does not depend on the generator.
    [[nodiscard]] static double darkMidbandGain() noexcept;

  private:
    analog::network::SeriesRlcCompanion magnetizing_{};
    analog::network::SeriesRlcCompanion winding_{};
    double sourceAmpsPerLineVolt_ = 0.0;
    double secondaryOhms_ = 0.0; // Thevenin resistance at node A
    double tapShare_ = 0.0;      // open node B over open node A
    double tapOhms_ = 0.0;       // Thevenin resistance at node B
};

// Runs for every sample, so it is here for inlining.
// Node C: the circuit with the cell at its small-signal conductance.
inline InputAttenuator::CellFeed InputAttenuator::feedFor(double cellSiemens,
                                                          double r7Ohms) const noexcept {
    const double feedOhms = tapOhms_ + r7Ohms;
    const double feedSiemens = 1.0 / feedOhms;
    const double nodeOhms = 1.0 / (feedSiemens + 1.0 / values::r1Ohms + cellSiemens);
    return {feedSiemens, nodeOhms, cellSiemens * nodeOhms};
}

// Down the ladder as Thevenin sources to the cell, then back up with the branch currents.
inline AttenuatorPairVolts InputAttenuator::processPair(State &left, State &right,
                                                        analog::math::DoublePair lineVolts,
                                                        const CellFeed &feed) const noexcept {
    using analog::math::DoublePair;
    using analog::math::pairOf;
    using analog::math::splat;
    const CapacitorBranchPair winding(winding_, left.winding, right.winding);
    const DoublePair inductorStep = splat(magnetizing_.inductorStep);
    const DoublePair inductorSiemens = splat(magnetizing_.conductance);
    const DoublePair inductorAmps = pairOf(left.magnetizingAmps, right.magnetizingAmps);
    const DoublePair inductorVolts = pairOf(left.magnetizingVolts, right.magnetizingVolts);
    const DoublePair inductorHistory = splat(0.0) - inductorStep * inductorAmps - inductorVolts;

    // Node A with the attenuator behind it open.
    const DoublePair openSecondary =
        splat(secondaryOhms_) * (splat(sourceAmpsPerLineVolt_) * lineVolts +
                                 inductorSiemens * inductorHistory + winding.historyAmps());
    const DoublePair openTap = openSecondary * splat(tapShare_);
    const DoublePair cell = openTap * splat(feed.feedSiemens) * splat(feed.nodeOhms);
    const DoublePair r7Amps = (openTap - cell) * splat(feed.feedSiemens);
    const DoublePair tap = openTap - splat(tapOhms_) * r7Amps;
    const DoublePair secondary =
        openSecondary - splat(secondaryOhms_) * (r7Amps + tap / splat(values::r2Ohms));

    const DoublePair nextAmps = inductorSiemens * (secondary - inductorHistory);
    const DoublePair nextVolts = inductorStep * (nextAmps - inductorAmps) - inductorVolts;
    left.magnetizingAmps = leftOf(nextAmps);
    right.magnetizingAmps = rightOf(nextAmps);
    left.magnetizingVolts = leftOf(nextVolts);
    right.magnetizingVolts = rightOf(nextVolts);
    winding.advance(left.winding, right.winding, secondary);
    return {secondary, tap, cell - splat(values::cellEven * feed.cellShare) * abs(cell)};
}

} // namespace analog::la_aa
