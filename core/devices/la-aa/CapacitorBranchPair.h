#pragma once

#include "components/math/DoublePair.h"
#include "components/network/SeriesRlcBranch.h"

namespace analog::la_aa {

struct CapacitorState {
    double volts = 0.0;
    double amps = 0.0;
    bool operator==(const CapacitorState &) const = default;
};

// SeriesRlcBranch.h without the inductor, for two channels at once: a capacitor with or without a
// resistor in series. Reads both states when made; advance() writes them back.
class CapacitorBranchPair {
  public:
    CapacitorBranchPair(const analog::network::SeriesRlcCompanion &companion,
                        const CapacitorState &left, const CapacitorState &right) noexcept
        : conductance_(analog::math::splat(companion.conductance)),
          step_(analog::math::splat(companion.capacitorStep)),
          volts_(analog::math::pairOf(left.volts, right.volts)),
          amps_(analog::math::pairOf(left.amps, right.amps)), history_(volts_ + step_ * amps_) {}

    [[nodiscard]] analog::math::DoublePair historyAmps() const noexcept {
        return conductance_ * history_;
    }

    void advance(CapacitorState &left, CapacitorState &right,
                 analog::math::DoublePair branchVolts) const noexcept {
        const analog::math::DoublePair amps = conductance_ * (branchVolts - history_);
        const analog::math::DoublePair volts = volts_ + step_ * (amps + amps_);
        left = {leftOf(volts), leftOf(amps)};
        right = {rightOf(volts), rightOf(amps)};
    }

  private:
    analog::math::DoublePair conductance_;
    analog::math::DoublePair step_;
    analog::math::DoublePair volts_;
    analog::math::DoublePair amps_;
    analog::math::DoublePair history_;
};

} // namespace analog::la_aa
