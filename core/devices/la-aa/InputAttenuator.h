#pragma once

#include "components/network/SeriesRlcBranch.h"

#include <array>

namespace analog::la_aa {

struct AttenuatorVolts {
    double secondary; // node A, across the T1 secondary
    double tap;       // node B, drives the side-chain
    double cell;      // node C, across the T4 cell and the GAIN control
};

// Spec §4 S1 and S2 as one network, because the cell loads the transformer:
//   generator, T1, R5 -> node A -> R6 -> node B (R2) -> R7 -> node C (R1, cell)
// Solved once per sample without delay, including the cell's own voltage nonlinearity. The
// conductance of the cell is the caller's.
class InputAttenuator {
  public:
    struct State {
        analog::network::SeriesRlcState magnetizing;
        analog::network::SeriesRlcState winding;
    };

    // generatorOhms in [0, 100000], sampleRate in [44100, 3072000].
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
                                                const CellFeed &feed) const noexcept;
    [[nodiscard]] AttenuatorVolts processSample(State &state, double lineVolts, double cellSiemens,
                                                double r7Ohms) const noexcept {
        return processSample(state, lineVolts, feedFor(cellSiemens, r7Ohms));
    }
    // Two channels on one feed, each bit-identical to processSample().
    [[nodiscard]] std::array<AttenuatorVolts, 2> processPair(State &left, State &right,
                                                             double leftLineVolts,
                                                             double rightLineVolts,
                                                             const CellFeed &feed) const noexcept;

    // Line volts to cell volts in LIMIT with the cell dark, between the transformer's band edges.
    // By the definition of lineVolts it does not depend on the generator.
    [[nodiscard]] static double darkMidbandGain() noexcept;

  private:
    // Node A with the attenuator behind it open.
    [[nodiscard]] double openSecondaryVolts(const State &state, double lineVolts) const noexcept;
    // Back up the ladder from the solved cell voltage.
    [[nodiscard]] AttenuatorVolts finish(State &state, double openSecondary, double cellVolts,
                                         const CellFeed &feed) const noexcept;

    analog::network::SeriesRlcCompanion magnetizing_{};
    analog::network::SeriesRlcCompanion winding_{};
    double sourceAmpsPerLineVolt_ = 0.0;
    double secondaryOhms_ = 0.0; // Thevenin resistance at node A
    double tapShare_ = 0.0;      // open node B over open node A
    double tapOhms_ = 0.0;       // Thevenin resistance at node B
};

} // namespace analog::la_aa
