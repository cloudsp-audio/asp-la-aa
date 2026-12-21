// spec §4 P1 (panel light) and S2 (cell conductance).
#include "devices/la-aa/OptoCell.h"

#include "devices/la-aa/LevelingAmpValues.h"

#include <algorithm>
#include <cmath>

namespace analog::la_aa {

namespace {

// Slowest decay rate of the dark cell near rest, 1/s: the root x below the lowest emptyRate of
//   x (1 + sum of pull / (emptyRate - x)) = cellRate,
//   pull = storeSiemens emptyRate / halfSiemens of each trap
// The left side only rises there, so halving the interval finds it.
constexpr double slowestRate() noexcept {
    constexpr auto slowedBy = [](const values::TrapValues &trap, double x) {
        return trap.storeSiemens * trap.emptyRate / trap.halfSiemens / (trap.emptyRate - x);
    };
    double low = 0.0;
    double high = std::min(values::middleTrap.emptyRate, values::slowTrap.emptyRate);
    for (int i = 0; i < 40; ++i) {
        const double x = 0.5 * (low + high);
        const double left =
            x * (1.0 + slowedBy(values::middleTrap, x) + slowedBy(values::slowTrap, x));
        (left < values::cellRate ? low : high) = x;
    }
    return low;
}

} // namespace

void OptoCell::prepare(double sampleRate) noexcept {
    const auto stepOf = [sampleRate](const values::TrapValues &trap) -> TrapStep {
        const double empty = trap.emptyRate / sampleRate;
        return {empty, empty / trap.halfSiemens};
    };
    cellStep_ = values::cellRate / sampleRate;
    middleTrapStep_ = stepOf(values::middleTrap);
    slowTrapStep_ = stepOf(values::slowTrap);
}

const OptoCell::LightTable &OptoCell::sharedLightTable() noexcept {
    static const LightTable table = buildLightTable();
    return table;
}

OptoCell::LightTable OptoCell::buildLightTable() noexcept {
    LightTable table{};
    for (std::size_t i = 0; i < table.size(); ++i) {
        const double knees = static_cast<double>(i) / lightStepsPerKnee -
                             values::lightThresholdVolts / values::lightKneeVolts;
        const double foot = std::exp(knees);
        table[i] = {values::lightKneeVolts * std::log1p(foot),
                    values::lightKneeVolts / lightStepsPerKnee * foot / (1.0 + foot)};
    }
    return table;
}

// Cubic Hermite interpolation of s ln(1 + exp(x / s)), within 1 part in 10^6 of it. Past the
// table it is x, at most 1e-7 V too low.
double OptoCell::voltsOverThreshold(double panelVolts) const noexcept {
    constexpr double stepsPerVolt = lightStepsPerKnee / values::lightKneeVolts;
    const double volts = std::abs(panelVolts);
    const double position = volts * stepsPerVolt;
    if (!(position < static_cast<double>(lightIntervals))) // also NaN, which must not be an index
        return volts - values::lightThresholdVolts;
    const auto index = static_cast<std::size_t>(position);
    const double t = position - static_cast<double>(index);
    const LightPoint &from = (*lightTable_)[index];
    const LightPoint &to = (*lightTable_)[index + 1];
    const double step = to.overVolts - from.overVolts;
    const double bendFrom = from.rise - step;
    const double bendTo = step - to.rise;
    return from.overVolts + t * (step + (1.0 - t) * ((1.0 - t) * bendFrom + t * bendTo));
}

// The filling rate grows with the carriers, far past what an explicit step can follow. This is the
// implicit one: the result stays in 0 to 1 for any carriers and sample rate.
analog::math::DoublePair OptoCell::nextTrapFills(const State &state) const noexcept {
    using analog::math::pairOf;
    using analog::math::splat;
    const auto filling =
        pairOf(middleTrapStep_.fill, slowTrapStep_.fill) * splat(state.carrierSiemens);
    return (pairOf(state.middleTrapFill, state.slowTrapFill) + filling) /
           (splat(1.0) + pairOf(middleTrapStep_.empty, slowTrapStep_.empty) + filling);
}

void OptoCell::processSample(State &state, double panelVolts) const noexcept {
    const double over = voltsOverThreshold(panelVolts);
    const double carriers = state.carrierSiemens;
    const analog::math::DoublePair fills = nextTrapFills(state);
    const double middleTrapFill = leftOf(fills);
    const double slowTrapFill = rightOf(fills);
    const double trapped =
        values::middleTrap.storeSiemens * (middleTrapFill - state.middleTrapFill) +
        values::slowTrap.storeSiemens * (slowTrapFill - state.slowTrapFill);
    const double total = carriers + cellStep_ * values::lightSiemens * over - trapped;
    state.carrierSiemens = std::max(total, 0.0) / (1.0 + cellStep_);
    state.middleTrapFill = middleTrapFill;
    state.slowTrapFill = slowTrapFill;
}

double OptoCell::settleSeconds() noexcept {
    constexpr double rate = slowestRate();
    return std::log(1.0e6) / rate;
}

} // namespace analog::la_aa
