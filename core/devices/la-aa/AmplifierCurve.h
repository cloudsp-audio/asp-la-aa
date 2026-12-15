#pragma once

#include "devices/la-aa/AmplifierValues.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <vector>

namespace analog::la_aa {

// Idle voltages against ground.
struct AmplifierIdle {
    double railVolts, firstPlate, firstCathode, secondPlate, secondCathode, upperPlate, outputNode,
        lowerCathode, feedbackNode;
};

// Around idle, loop open, at mid-band.
struct AmplifierSmallSignal {
    double feedbackWeight;  // the first cathode counts this much more than the first grid
    double firstStageOhms;  // source resistance into C1
    double secondStageGain; // grid to plate, magnitude
    double outputOhms;      // at the output node, with the load on
    double firstPlateGain;  // first plate volts per first grid volt, signed
};

struct CurvePoint {
    double volts;
    double slope;
};

// The curve with C2 charged by c2ShiftVolts more than at idle, and the grid currents that move the
// bias: they charge C1 and C2 during loud signals.
struct ShiftedCurvePoint {
    CurvePoint output;
    double secondGridAmps; // grid current of the second stage, minus idle; charges C1
    double c2Amps; // into C2 from the upper output grid (its grid current and R15), minus idle
};

// Grid voltages of one curve. Steps are powers of two, so idle lies exactly on a node and
// multiplying by the steps per volt is exactly dividing by the step. The positive end is flat well
// before +1/4 V. On the negative side the first stage cuts off slowly and needs the tail.
namespace curve_grid {
constexpr double centreStepVolts = 1.0 / 2048.0;
constexpr double centreStepsPerVolt = 2048.0;
constexpr std::size_t centreHalfIntervals = 512;
constexpr double centreReachVolts = centreStepVolts * centreHalfIntervals;
constexpr double tailStepVolts = 1.0 / 32.0;
constexpr double tailStepsPerVolt = 32.0;
constexpr std::size_t tailIntervals = 256;
constexpr double lowestVolts = -centreReachVolts - tailStepVolts * tailIntervals;
constexpr std::size_t centrePoints = 2 * centreHalfIntervals + 1;
constexpr std::size_t pointsPerCurve = centrePoints + tailIntervals + 1; // centre, then tail
static_assert(centreStepVolts * centreStepsPerVolt == 1.0 &&
              tailStepVolts * tailStepsPerVolt == 1.0);
} // namespace curve_grid

// Spec §4 S3 and S4: the four triodes of the line amplifier as one static curve, from the first
// grid to the output node with the feedback loop open. Both are deviations from idle. prepare()
// solves the circuit itself, so the curve holds at mid-band: the coupling capacitors, the rail and
// the feedback node stay at their idle voltages. The charge of C2 is the curve's second input, so
// the bias shift of the output pair is in it; OutputAmplifier moves C1 and C2 with the currents.
class AmplifierCurve {
  public:
    // Where a grid voltage lies on every curve: the left node of its interval, or an end node.
    struct GridSpot {
        std::size_t offset;
        double fraction;
        double stepVolts;
        double stepsPerVolt;
        bool atEnd;
    };

    // The grid currents' change per grid volt, from the same interval and blend as at().
    struct CurrentRates {
        double secondGridAmps;
        double c2Amps;
    };

    // The two solved curves around one C2 charge and the blend between them.
    struct Slice {
        std::size_t first; // the lower curve's first point
        double fraction;
    };

    // r22Ohms in [20e3, 100e3], loadOhms in [600, 100e3]. Never on the audio thread: takes
    // milliseconds and allocates about 1.1 MB, unless another curve in the process already holds
    // these values, which it then shares. Thread-safe. False if a value is outside its range, the
    // memory is missing or the circuit could not be solved: the curve must not be used then.
    [[nodiscard]] bool prepare(double r22Ohms,
                               double loadOhms = amplifier_values::loadOhms) noexcept;

    // Any grid voltage, C2 at idle. 0 gives exactly 0, and the curve is constant beyond its ends.
    [[nodiscard]] CurvePoint at(double gridVolts) const noexcept;
    // Any grid voltage and C2 charge; linear between the solved charges, constant beyond them.
    [[nodiscard]] ShiftedCurvePoint at(double gridVolts, double c2ShiftVolts) const noexcept;

    // The same as at(gridVolts, c2ShiftVolts), bit for bit, with the slice picked once for many
    // grid voltages.
    [[nodiscard]] Slice sliceAt(double c2ShiftVolts) const noexcept;
    [[nodiscard]] ShiftedCurvePoint at(const Slice &slice, double gridVolts) const noexcept;
    // The same with the spot found once, so the caller can keep it for ratesAt().
    [[nodiscard]] static GridSpot spotOf(double gridVolts) noexcept;
    [[nodiscard]] ShiftedCurvePoint at(const Slice &slice, const GridSpot &spot) const noexcept;
    [[nodiscard]] CurrentRates ratesAt(const Slice &slice, const GridSpot &spot) const noexcept;

    // The solved C2 charges, volts more than at idle: its grid side lower by that much.
    static constexpr double lowestC2ShiftVolts = -4.0;
    static constexpr double c2ShiftStepVolts = 4.0;
    static constexpr std::size_t c2ShiftCount = 9;

    [[nodiscard]] const AmplifierIdle &idle() const noexcept { return idle_; }
    [[nodiscard]] const AmplifierSmallSignal &smallSignal() const noexcept { return smallSignal_; }

  private:
    static constexpr std::size_t idleShift = 1; // the curve with C2 at idle
    static_assert(lowestC2ShiftVolts + idleShift * c2ShiftStepVolts == 0.0);

    [[nodiscard]] static CurvePoint between(const CurvePoint &left, const CurvePoint &right,
                                            const GridSpot &spot) noexcept;
    [[nodiscard]] static ShiftedCurvePoint pointAt(const ShiftedCurvePoint *curve,
                                                   const GridSpot &spot) noexcept;

    // The Hermite terms of the interval right of a point, made with between()'s operations, so a
    // read gives the same bits from a plain polynomial. One cache line each.
    struct alignas(64) IntervalTerms {
        double volts;
        double leftRise;
        double square;
        double cube;
        double secondGridAmps;
        double secondGridAmpsRise;
        double c2Amps;
        double c2AmpsRise;
    };

    [[nodiscard]] static ShiftedCurvePoint termsAt(const IntervalTerms &terms,
                                                   const GridSpot &spot) noexcept;

    // Read-only once made.
    struct Solved {
        double r22Ohms;
        double loadOhms;
        AmplifierIdle idle;
        AmplifierSmallSignal smallSignal;
        std::vector<ShiftedCurvePoint> points; // c2ShiftCount curves, one after the other
        std::vector<IntervalTerms>
            terms; // one per point; unused at the last centre and tail points
    };

    [[nodiscard]] static std::shared_ptr<const Solved> sharedSolution(double r22Ohms,
                                                                      double loadOhms) noexcept;
    // Throws std::bad_alloc.
    [[nodiscard]] static bool solve(double r22Ohms, double loadOhms, Solved &solved);
    // Throws std::bad_alloc.
    static void fillTerms(Solved &solved);

    std::shared_ptr<const Solved> solved_;
    const ShiftedCurvePoint *points_ = nullptr; // solved_->points
    const IntervalTerms *terms_ = nullptr;      // solved_->terms
    AmplifierIdle idle_{};
    AmplifierSmallSignal smallSignal_{};
};

// The lookups run several times per sample, so they are here for inlining.

inline AmplifierCurve::GridSpot AmplifierCurve::spotOf(double gridVolts) noexcept {
    using namespace curve_grid;
    if (!(gridVolts > lowestVolts)) // also catches NaN, which must not become an index
        return {centrePoints, 0.0, 0.0, 0.0, true};
    if (gridVolts >= centreReachVolts)
        return {centrePoints - 1, 0.0, 0.0, 0.0, true};
    const bool inCentre = gridVolts >= -centreReachVolts;
    const double stepVolts = inCentre ? centreStepVolts : tailStepVolts;
    const double stepsPerVolt = inCentre ? centreStepsPerVolt : tailStepsPerVolt;
    const double position =
        (gridVolts - (inCentre ? -centreReachVolts : lowestVolts)) * stepsPerVolt;
    // Just below an end, rounding can put the position on the last node.
    const std::size_t lastInterval = inCentre ? 2 * centreHalfIntervals - 1 : tailIntervals - 1;
    const std::size_t index = std::min(static_cast<std::size_t>(position), lastInterval);
    return {(inCentre ? 0 : centrePoints) + index, position - static_cast<double>(index), stepVolts,
            stepsPerVolt, false};
}

// Cubic Hermite.
inline CurvePoint AmplifierCurve::between(const CurvePoint &left, const CurvePoint &right,
                                          const GridSpot &spot) noexcept {
    const double fraction = spot.fraction;
    const double rise = right.volts - left.volts;
    const double leftRise = left.slope * spot.stepVolts;
    const double rightRise = right.slope * spot.stepVolts;
    const double square = 3.0 * rise - 2.0 * leftRise - rightRise;
    const double cube = leftRise + rightRise - 2.0 * rise;
    return {left.volts + fraction * (leftRise + fraction * (square + fraction * cube)),
            (leftRise + fraction * (2.0 * square + fraction * 3.0 * cube)) * spot.stepsPerVolt};
}

inline ShiftedCurvePoint AmplifierCurve::pointAt(const ShiftedCurvePoint *curve,
                                                 const GridSpot &spot) noexcept {
    const ShiftedCurvePoint &left = curve[spot.offset];
    if (spot.atEnd)
        return left;
    const ShiftedCurvePoint &right = curve[spot.offset + 1];
    const double fraction = spot.fraction;
    return {between(left.output, right.output, spot),
            left.secondGridAmps + fraction * (right.secondGridAmps - left.secondGridAmps),
            left.c2Amps + fraction * (right.c2Amps - left.c2Amps)};
}

inline ShiftedCurvePoint AmplifierCurve::termsAt(const IntervalTerms &terms,
                                                 const GridSpot &spot) noexcept {
    const double fraction = spot.fraction;
    return {{terms.volts +
                 fraction * (terms.leftRise + fraction * (terms.square + fraction * terms.cube)),
             (terms.leftRise + fraction * (2.0 * terms.square + fraction * 3.0 * terms.cube)) *
                 spot.stepsPerVolt},
            terms.secondGridAmps + fraction * terms.secondGridAmpsRise,
            terms.c2Amps + fraction * terms.c2AmpsRise};
}

inline CurvePoint AmplifierCurve::at(double gridVolts) const noexcept {
    return pointAt(points_ + idleShift * curve_grid::pointsPerCurve, spotOf(gridVolts)).output;
}

inline ShiftedCurvePoint AmplifierCurve::at(double gridVolts, double c2ShiftVolts) const noexcept {
    return at(sliceAt(c2ShiftVolts), gridVolts);
}

inline AmplifierCurve::Slice AmplifierCurve::sliceAt(double c2ShiftVolts) const noexcept {
    constexpr double lastShift = static_cast<double>(c2ShiftCount - 1);
    const double position =
        std::clamp((c2ShiftVolts - lowestC2ShiftVolts) / c2ShiftStepVolts, 0.0, lastShift);
    const std::size_t index = std::min(static_cast<std::size_t>(position), c2ShiftCount - 2);
    return {index * curve_grid::pointsPerCurve, position - static_cast<double>(index)};
}

inline ShiftedCurvePoint AmplifierCurve::at(const Slice &slice, double gridVolts) const noexcept {
    return at(slice, spotOf(gridVolts));
}

// Table ends read the points, which hold the flat ends' slope of 0.
inline ShiftedCurvePoint AmplifierCurve::at(const Slice &slice,
                                            const GridSpot &spot) const noexcept {
    const std::size_t lower = slice.first + spot.offset;
    const std::size_t upper = lower + curve_grid::pointsPerCurve;
    const ShiftedCurvePoint low = spot.atEnd ? points_[lower] : termsAt(terms_[lower], spot);
    const ShiftedCurvePoint high = spot.atEnd ? points_[upper] : termsAt(terms_[upper], spot);
    const auto mix = [&slice](double a, double b) { return a + slice.fraction * (b - a); };
    return {{mix(low.output.volts, high.output.volts), mix(low.output.slope, high.output.slope)},
            mix(low.secondGridAmps, high.secondGridAmps),
            mix(low.c2Amps, high.c2Amps)};
}

inline AmplifierCurve::CurrentRates AmplifierCurve::ratesAt(const Slice &slice,
                                                            const GridSpot &spot) const noexcept {
    if (spot.atEnd)
        return {0.0, 0.0};
    const IntervalTerms &low = terms_[slice.first + spot.offset];
    const IntervalTerms &high = terms_[slice.first + spot.offset + curve_grid::pointsPerCurve];
    const auto mix = [&slice](double a, double b) { return a + slice.fraction * (b - a); };
    return {mix(low.secondGridAmpsRise, high.secondGridAmpsRise) * spot.stepsPerVolt,
            mix(low.c2AmpsRise, high.c2AmpsRise) * spot.stepsPerVolt};
}

} // namespace analog::la_aa
