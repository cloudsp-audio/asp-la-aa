#pragma once

#include "components/math/SquareMatrix.h"
#include "components/network/SeriesRlcBranch.h"

#include <array>
#include <cstddef>

namespace analog::la_aa {

// Spec §4 P1: from the PEAK REDUCTION wiper to the light panel.
//   V3 with R31, C8 and R33 -> C9 -> R37 with C12 across it -> node S (R3, C6 + R30)
//   -> V4, a static curve on its load line -> C11 -> panel (R8, panel capacitance)
// The swing limit of V4's plate sets the ceiling on gain reduction. Voltages are deviations from
// idle, so silence gives exactly 0. Not modeled: V4's bias shift, screen sag and grid current.
class SideChainDrive {
  public:
    struct State {
        analog::network::SeriesRlcState c8;
        analog::network::SeriesRlcState c9;
        analog::network::SeriesRlcState c12;
        analog::network::SeriesRlcState bassLift; // C6 and R30
        double plateVolts = 0.0;
        double lowPassVolts = 0.0; // panel without R8
        double slowVolts = 0.0;    // what R8 takes from it
    };

    // sampleRate in [44100, 3072000].
    void prepare(double sampleRate) noexcept;

    // R37, 0 (flat) to 1e6 ohm. Real-time safe; inverts a 4 x 4 matrix.
    void setHfSidechainOhms(double r37Ohms) noexcept;

    // Returns the panel voltage. r3Share, 0 to 1, is the part of node S that reaches V4.
    [[nodiscard]] double processSample(State &state, double wiperVolts,
                                       double r3Share = 1.0) const noexcept;

  private:
    // V4 grid from -16 to +16 V around idle in steps of 1/32 V: beyond cutoff on one side and far
    // into the flat end of the curve on the other.
    static constexpr int tableStepsPerVolt = 32;
    static constexpr int tableHalfRangeVolts = 16;
    static constexpr std::size_t tableIntervals =
        static_cast<std::size_t>(2 * tableHalfRangeVolts * tableStepsPerVolt);

    using V4Table = std::array<double, tableIntervals + 1>;

    // The same for every instance, so the first one builds it for the process; read-only after.
    [[nodiscard]] static const V4Table &sharedV4Table() noexcept;
    [[nodiscard]] static V4Table buildV4Table() noexcept;
    [[nodiscard]] double v4PlateVolts(double gridVolts) const noexcept;
    void preparePanel(double samplePeriod) noexcept;
    [[nodiscard]] double panelVolts(State &state, double plateVolts) const noexcept;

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
    const V4Table *v4Table_ = &sharedV4Table();
};

} // namespace analog::la_aa
