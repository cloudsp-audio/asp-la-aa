// spec §4 S1 (input transformer) and S2 (R5, R6, R7, R1, R2 and the cell).
#include "devices/la-aa/InputAttenuator.h"

#include "components/math/DoublePair.h"
#include "components/transformer/TransformerSourceBranch.h"
#include "devices/la-aa/LevelingAmpValues.h"

#include <cmath>
#include <limits>

namespace analog::la_aa {

namespace {

constexpr int cellIterations = 2;

constexpr double parallel(double a, double b) noexcept { return a * b / (a + b); }

// What the dark unit in LIMIT puts across the secondary and shows at its input terminals.
constexpr double darkCellNodeOhms = values::r7Ohms + values::r1Ohms;
constexpr double darkTapOhms = parallel(values::r2Ohms, darkCellNodeOhms);
constexpr double darkLoadOhms = parallel(values::r5Ohms, values::r6Ohms + darkTapOhms);
constexpr double darkInputOhms =
    values::inputPrimaryOhms + darkLoadOhms / (values::inputTurnsRatio * values::inputTurnsRatio);

// Solves v (1 + cellShare a (sqrt(1 + (v / v1)^2) - 1)) = openVolts, cellShare from 0 to 1, with
// x = |v| / v1 and target = |openVolts| / v1. Newton from the root of the same equation with
// sqrt(1 + x^2) taken as x + 1 / (2 x): b x^2 + (1 - b) x + b / 2 = target. That start lies close
// to the root at every level, where the open voltage was far off at high levels.
double solveCellVolts(double openVolts, double cellShare) noexcept {
    const double bend = values::cellBendAmount * cellShare;
    const double target = std::abs(openVolts) / values::cellBendVolts;
    const double reduced = std::max(target - 0.5 * bend, 0.0);
    double x = 2.0 * reduced /
               ((1.0 - bend) + std::sqrt((1.0 - bend) * (1.0 - bend) + 4.0 * bend * reduced));
    for (int i = 0; i < cellIterations; ++i) {
        const double squared = x * x;
        const double root = std::sqrt(1.0 + squared);
        x = (target * root + bend * squared * x) /
            ((1.0 - bend) * root + bend * (1.0 + 2.0 * squared));
    }
    return std::copysign(x * values::cellBendVolts, openVolts);
}

// solveCellVolts() for two channels, the same operations in the same order.
std::array<double, 2> solveCellVoltsPair(double leftOpenVolts, double rightOpenVolts,
                                         double cellShare) noexcept {
    using namespace analog::math;
    const DoublePair one = splat(1.0);
    const DoublePair bend = splat(values::cellBendAmount * cellShare);
    const DoublePair keep = one - bend;
    const DoublePair target =
        abs(pairOf(leftOpenVolts, rightOpenVolts)) / splat(values::cellBendVolts);
    const DoublePair reduced = maxPair(target - splat(0.5) * bend, splat(0.0));
    DoublePair x = splat(2.0) * reduced / (keep + sqrt(keep * keep + splat(4.0) * bend * reduced));
    for (int i = 0; i < cellIterations; ++i) {
        const DoublePair squared = x * x;
        const DoublePair root = sqrt(one + squared);
        x = (target * root + bend * squared * x) /
            (keep * root + bend * (one + splat(2.0) * squared));
    }
    const DoublePair volts = x * splat(values::cellBendVolts);
    return {std::copysign(leftOf(volts), leftOpenVolts),
            std::copysign(rightOf(volts), rightOpenVolts)};
}

} // namespace

void InputAttenuator::prepare(double generatorOhms, double sampleRate) noexcept {
    const analog::transformer::TheveninSource source = analog::transformer::computeTheveninSource(
        {generatorOhms + values::inputPrimaryOhms, values::inputTurnsRatio, values::r5Ohms});
    const double emfPerLineVolt = 1.0 + generatorOhms / darkInputOhms;
    sourceAmpsPerLineVolt_ = emfPerLineVolt * source.emfGain / source.seriesOhms;

    // The primary inductance seen from the secondary; infinite farads leave a plain inductor.
    const double secondaryHenries =
        values::inputPrimaryHenries * values::inputTurnsRatio * values::inputTurnsRatio;
    const double samplePeriod = 1.0 / sampleRate;
    magnetizing_ = analog::network::makeCompanion(
        {0.0, secondaryHenries, std::numeric_limits<double>::infinity()}, samplePeriod);
    winding_ = analog::network::makeCompanion({0.0, 0.0, values::inputWindingFarads}, samplePeriod);

    secondaryOhms_ =
        1.0 / (1.0 / source.seriesOhms + magnetizing_.conductance + winding_.conductance);
    tapShare_ = values::r2Ohms / (secondaryOhms_ + values::r6Ohms + values::r2Ohms);
    tapOhms_ = (secondaryOhms_ + values::r6Ohms) * tapShare_;
}

// Node C: the circuit with the cell at its small-signal conductance, then the cell's bend.
InputAttenuator::CellFeed InputAttenuator::feedFor(double cellSiemens,
                                                   double r7Ohms) const noexcept {
    const double feedOhms = tapOhms_ + r7Ohms;
    const double feedSiemens = 1.0 / feedOhms;
    const double nodeOhms = 1.0 / (feedSiemens + 1.0 / values::r1Ohms + cellSiemens);
    return {feedSiemens, nodeOhms, cellSiemens * nodeOhms};
}

// Down the ladder as Thevenin sources to the cell, then back up with the branch currents.
AttenuatorVolts InputAttenuator::processSample(State &state, double lineVolts,
                                               const CellFeed &feed) const noexcept {
    const double openSecondary = openSecondaryVolts(state, lineVolts);
    const double openTap = openSecondary * tapShare_;
    const double cell = solveCellVolts(openTap * feed.feedSiemens * feed.nodeOhms, feed.cellShare);
    return finish(state, openSecondary, cell, feed);
}

std::array<AttenuatorVolts, 2> InputAttenuator::processPair(State &left, State &right,
                                                            double leftLineVolts,
                                                            double rightLineVolts,
                                                            const CellFeed &feed) const noexcept {
    const double leftOpen = openSecondaryVolts(left, leftLineVolts);
    const double rightOpen = openSecondaryVolts(right, rightLineVolts);
    const std::array<double, 2> cells = solveCellVoltsPair(
        leftOpen * tapShare_ * feed.feedSiemens * feed.nodeOhms,
        rightOpen * tapShare_ * feed.feedSiemens * feed.nodeOhms, feed.cellShare);
    return {finish(left, leftOpen, cells[0], feed), finish(right, rightOpen, cells[1], feed)};
}

double InputAttenuator::openSecondaryVolts(const State &state, double lineVolts) const noexcept {
    return secondaryOhms_ *
           (sourceAmpsPerLineVolt_ * lineVolts +
            magnetizing_.conductance *
                analog::network::historyVolts(magnetizing_, state.magnetizing) +
            winding_.conductance * analog::network::historyVolts(winding_, state.winding));
}

AttenuatorVolts InputAttenuator::finish(State &state, double openSecondary, double cellVolts,
                                        const CellFeed &feed) const noexcept {
    const double openTap = openSecondary * tapShare_;
    const double r7Amps = (openTap - cellVolts) * feed.feedSiemens;
    const double tap = openTap - tapOhms_ * r7Amps;
    const double secondary = openSecondary - secondaryOhms_ * (r7Amps + tap / values::r2Ohms);
    analog::network::advance(magnetizing_, state.magnetizing, secondary);
    analog::network::advance(winding_, state.winding, secondary);
    return {secondary, tap, cellVolts};
}

double InputAttenuator::darkMidbandGain() noexcept {
    const double secondary =
        darkLoadOhms / (values::inputTurnsRatio * darkInputOhms); // ratio * load / (ratio^2 * in)
    const double tap = darkTapOhms / (values::r6Ohms + darkTapOhms);
    return secondary * tap * values::r1Ohms / darkCellNodeOhms;
}

} // namespace analog::la_aa
