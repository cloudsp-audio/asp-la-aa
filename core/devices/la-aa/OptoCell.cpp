// spec §4 P1 (panel light) and S2 (cell conductance).
#include "devices/la-aa/OptoCell.h"

#include "devices/la-aa/LevelingAmpValues.h"

#include <algorithm>
#include <cmath>

namespace analog::la_aa {

namespace {

// Siemens held by the fast trap, for the carriers it is in balance with.
double trappedSiemens(double carrierSiemens) noexcept {
    return values::trapStoreSiemens * carrierSiemens / (carrierSiemens + values::trapHalfSiemens);
}

// The carriers that are left free when the fast trap has taken its share of the total: the positive
// root of g^2 - excess g - trapHalf total = 0. Each form avoids a difference of near-equal numbers.
double freeSiemens(double totalSiemens) noexcept {
    const double excess = totalSiemens - values::trapStoreSiemens - values::trapHalfSiemens;
    const double product = values::trapHalfSiemens * totalSiemens;
    const double root = std::sqrt(excess * excess + 4.0 * product);
    return excess > 0.0 ? 0.5 * (excess + root) : 2.0 * product / (root - excess);
}

// Slowest decay rate of the dark cell near rest, 1/s: the root x below the lowest emptyRate of
//   x (1 + trapStore / trapHalf + sum of pull / (emptyRate - x)) = lightRate,
//   pull = storeSiemens emptyRate / halfSiemens of the middle and the slow trap
// The left side only rises there, so halving the interval finds it.
constexpr double slowestRate() noexcept {
    constexpr auto slowedBy = [](const values::TrapValues &trap, double x) {
        return trap.storeSiemens * trap.emptyRate / trap.halfSiemens / (trap.emptyRate - x);
    };
    double low = 0.0;
    double high = std::min(values::middleTrap.emptyRate, values::slowTrap.emptyRate);
    for (int i = 0; i < 40; ++i) {
        const double x = 0.5 * (low + high);
        const double left = x * (1.0 + values::trapStoreSiemens / values::trapHalfSiemens +
                                 slowedBy(values::middleTrap, x) + slowedBy(values::slowTrap, x));
        (left < values::lightRate ? low : high) = x;
    }
    return low;
}

} // namespace

void OptoCell::prepare(double sampleRate) noexcept {
    const auto stepOf = [sampleRate](const values::TrapValues &trap) -> TrapStep {
        const double empty = trap.emptyRate / sampleRate;
        return {empty, empty / trap.halfSiemens};
    };
    halfChargeStep_ = 0.5 * values::panelChargeRate / sampleRate;
    lightStep_ = values::lightRate / sampleRate;
    middleTrapStep_ = stepOf(values::middleTrap);
    slowTrapStep_ = stepOf(values::slowTrap);
}

double OptoCell::siemens(const State &state) const noexcept {
    return values::darkSiemens + state.carrierSiemens;
}

// The filling rate grows with the carriers, far past what an explicit step can follow. This is the
// implicit one: the result stays in 0 to 1 for any carriers and sample rate.
double OptoCell::nextFill(double fill, const TrapStep &step, double carrierSiemens) noexcept {
    const double filling = step.fill * carrierSiemens;
    return (fill + filling) / (1.0 + step.empty + filling);
}

void OptoCell::processSample(State &state, double panelVolts) const noexcept {
    // The charge moves in two half steps, the later one at the rate of the last sample. One full
    // step would lose light at high frequencies, where a cycle has few samples.
    const double firstHalf = state.chargeToMove;
    state.panelCharge += firstHalf;
    // V4 cannot reach its supply, so the limit only keeps absurd input finite.
    const double field =
        std::clamp(panelVolts, -values::supplyVolts, values::supplyVolts) - state.panelCharge;
    const double over = std::max(std::abs(field) - values::lightThresholdVolts, 0.0);
    // The implicit step secondHalf = halfChargeStep (over - secondHalf)^2, solved. Below the
    // threshold it is exactly 0, so the solve is skipped there.
    double secondHalf = 0.0;
    if (over != 0.0) {
        const double root = 1.0 + std::sqrt(1.0 + 4.0 * halfChargeStep_ * over);
        secondHalf = 4.0 * halfChargeStep_ * over * over / (root * root);
    }
    state.chargeToMove = std::copysign(secondHalf, field);
    state.panelCharge += state.chargeToMove;
    const double moved = std::abs(firstHalf) + secondHalf;

    const double carriers = state.carrierSiemens;
    const double middleTrapFill = nextFill(state.middleTrapFill, middleTrapStep_, carriers);
    const double slowTrapFill = nextFill(state.slowTrapFill, slowTrapStep_, carriers);
    // The light is moved per sample period, so lightRate times the light no longer contains it.
    // From 44.1 kHz up one sample takes less than 7 % of the carriers: they cannot go below zero.
    constexpr double siemensPerVoltMoved = values::lightRate * values::lightSiemens * 1.0e-6;
    state.carrierSiemens = freeSiemens(
        carriers + trappedSiemens(carriers) + siemensPerVoltMoved * moved - lightStep_ * carriers -
        values::middleTrap.storeSiemens * (middleTrapFill - state.middleTrapFill) -
        values::slowTrap.storeSiemens * (slowTrapFill - state.slowTrapFill));
    state.middleTrapFill = middleTrapFill;
    state.slowTrapFill = slowTrapFill;
}

double OptoCell::settleSeconds() noexcept {
    constexpr double rate = slowestRate();
    return std::log(1.0e6) / rate;
}

} // namespace analog::la_aa
