// spec §4 S3, S4: idle point and open-loop curve of the line amplifier, from the circuit values.
#include "devices/la-aa/AmplifierCurve.h"

#include "components/math/SquareMatrix.h"
#include "devices/la-aa/AmplifierValues.h"
#include "devices/la-aa/LevelingAmpValues.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <new>

namespace analog::la_aa {

namespace {

using amplifier_values::TriodeLaw;

constexpr std::size_t heldNode = std::numeric_limits<std::size_t>::max();
constexpr std::size_t inputNode = heldNode - 1;

// One end of a part: the voltage of an unknown node plus a fixed voltage (a capacitor that keeps
// its charge), or only the fixed voltage for heldNode and inputNode.
struct Terminal {
    std::size_t node;
    double volts = 0.0;
};

constexpr Terminal ground{heldNode};
constexpr Terminal supply{heldNode, values::supplyVolts};

double softplus(double x) noexcept {
    constexpr double linearFrom = 40.0;
    return x > linearFrom ? x : std::log1p(std::exp(x));
}

double logistic(double x) noexcept { return 1.0 / (1.0 + std::exp(-x)); }

struct PlateCurrent {
    double amps;
    double gridSiemens;
    double plateSiemens;
};

PlateCurrent plateCurrent(const TriodeLaw &law, double gridVolts, double plateVolts) noexcept {
    constexpr double lowestPlateVolts = 0.01;
    constexpr double lowestDrive = 1.0e-12;
    const bool plateIsLow = plateVolts < lowestPlateVolts;
    const double plate = plateIsLow ? lowestPlateVolts : plateVolts;
    const double knee = std::sqrt(law.kneeVoltsSquared + plate * plate);
    const double bend = law.kneeSharpness * (1.0 / law.amplificationFactor + gridVolts / knee);
    const double drive = plate / law.kneeSharpness * softplus(bend);
    if (drive <= lowestDrive)
        return {2.0 * std::pow(lowestDrive, law.exponent) / law.currentDivisor, 0.0, 0.0};

    const double amps = 2.0 * std::pow(drive, law.exponent) / law.currentDivisor;
    const double siemens = law.exponent * amps / drive;
    const double gridShare = logistic(bend) * plate / knee;
    const double plateShare = drive / plate - gridShare * gridVolts * plate / (knee * knee);
    return {amps, siemens * gridShare, plateIsLow ? 0.0 : siemens * plateShare};
}

struct GridCurrent {
    double amps;
    double siemens;
};

GridCurrent gridCurrent(const TriodeLaw &law, double gridVolts) noexcept {
    using namespace amplifier_values;
    const double bend = gridSharpness * (gridVolts - law.gridOnsetVolts);
    const double drive = softplus(bend) / gridSharpness;
    if (!(drive > 0.0))
        return {0.0, 0.0};
    const double amps = gridPerveance * std::pow(drive, gridExponent);
    return {amps, gridExponent * amps / drive * logistic(bend)};
}

// Sum of the currents leaving each node, and its derivatives.
template <std::size_t N> struct NodeEquations {
    explicit NodeEquations(const std::array<double, N> &volts) noexcept : nodeVolts(volts) {}

    void addResistor(Terminal from, Terminal to, double ohms) noexcept {
        addAmps(from, to, (volts(from) - volts(to)) / ohms);
        addSiemens(from, to, from, 1.0 / ohms);
        addSiemens(from, to, to, -1.0 / ohms);
    }

    void addTriode(const TriodeLaw &law, Terminal plate, Terminal grid, Terminal cathode) noexcept {
        const double gridVolts = volts(grid) - volts(cathode);
        const auto plateSide = plateCurrent(law, gridVolts, volts(plate) - volts(cathode));
        addAmps(plate, cathode, plateSide.amps);
        addSiemens(plate, cathode, grid, plateSide.gridSiemens);
        addSiemens(plate, cathode, plate, plateSide.plateSiemens);
        addSiemens(plate, cathode, cathode, -plateSide.gridSiemens - plateSide.plateSiemens);
        const auto gridSide = gridCurrent(law, gridVolts);
        addAmps(grid, cathode, gridSide.amps);
        addSiemens(grid, cathode, grid, gridSide.siemens);
        addSiemens(grid, cathode, cathode, -gridSide.siemens);
    }

    const std::array<double, N> &nodeVolts;
    std::array<double, N> amps{};
    analog::math::SquareMatrix<N> siemens{};
    std::array<double, N> inputSiemens{};

  private:
    [[nodiscard]] double volts(Terminal terminal) const noexcept {
        return terminal.node < N ? nodeVolts[terminal.node] + terminal.volts : terminal.volts;
    }

    void addAmps(Terminal from, Terminal to, double value) noexcept {
        if (from.node < N)
            amps[from.node] += value;
        if (to.node < N)
            amps[to.node] -= value;
    }

    void addSiemens(Terminal from, Terminal to, Terminal control, double value) noexcept {
        if (from.node < N)
            addSiemens(from.node, control, value);
        if (to.node < N)
            addSiemens(to.node, control, -value);
    }

    void addSiemens(std::size_t row, Terminal control, double value) noexcept {
        if (control.node < N)
            siemens[row][control.node] += value;
        else if (control.node == inputNode)
            inputSiemens[row] += value;
    }
};

template <std::size_t N> struct Solution {
    std::array<double, N> volts{};
    std::array<double, N> voltsPerInputVolt{};
    analog::math::SquareMatrix<N> nodeOhms{};
};

// Damped Newton on the node voltages, starting from solution.volts.
template <std::size_t N, typename AddParts>
bool solveNodes(Solution<N> &solution, const AddParts &addParts) noexcept {
    constexpr int maxRounds = 200;
    constexpr double stepLimitVolts = 20.0;
    // Newton's error shrinks with the square of the step, so the result is far closer than this.
    constexpr double lastStepVolts = 1.0e-7;

    for (int round = 0; round < maxRounds; ++round) {
        NodeEquations<N> equations(solution.volts);
        addParts(equations);
        if (!analog::math::invert(equations.siemens, solution.nodeOhms))
            return false;

        std::array<double, N> step{};
        double largestStep = 0.0;
        for (std::size_t row = 0; row < N; ++row) {
            solution.voltsPerInputVolt[row] = 0.0;
            for (std::size_t column = 0; column < N; ++column) {
                const double ohms = solution.nodeOhms[row][column];
                step[row] -= ohms * equations.amps[column];
                solution.voltsPerInputVolt[row] -= ohms * equations.inputSiemens[column];
            }
            if (!std::isfinite(step[row]))
                return false;
            largestStep = std::max(largestStep, std::abs(step[row]));
        }
        const double scale = largestStep > stepLimitVolts ? stepLimitVolts / largestStep : 1.0;
        for (std::size_t row = 0; row < N; ++row)
            solution.volts[row] += scale * step[row];
        if (largestStep < lastStepVolts)
            return true;
    }
    return false;
}

struct AmplifierTerminals {
    Terminal rail, firstGrid, firstPlate, firstCathode, secondGrid, secondPlate, secondCathode,
        upperGrid, upperPlate, upperCathode, outputNode, lowerGrid, lowerCathode, feedbackNode;
};

// The parts that both solves share.
template <std::size_t N>
void addAmplifier(NodeEquations<N> &equations, const AmplifierTerminals &at) noexcept {
    using namespace amplifier_values;
    equations.addResistor(at.rail, at.firstPlate, r9Ohms);
    equations.addTriode(voltageTriode, at.firstPlate, at.firstGrid, at.firstCathode);
    equations.addResistor(at.firstCathode, ground, r10Ohms);
    equations.addResistor(at.feedbackNode, at.firstCathode, r11Ohms);

    equations.addResistor(at.secondGrid, ground, r12Ohms);
    equations.addResistor(at.rail, at.secondPlate, r13Ohms);
    equations.addTriode(voltageTriode, at.secondPlate, at.secondGrid, at.secondCathode);
    equations.addResistor(at.secondCathode, ground, r14Ohms);

    equations.addResistor(at.upperGrid, at.outputNode, r15Ohms);
    equations.addResistor(supply, at.upperPlate, r17Ohms);
    equations.addTriode(outputTriode, at.upperPlate, at.upperGrid, at.upperCathode);
    equations.addResistor(at.upperCathode, at.outputNode, r18Ohms);

    equations.addResistor(at.lowerGrid, ground, r19Ohms);
    equations.addTriode(outputTriode, at.outputNode, at.lowerGrid, at.lowerCathode);
    equations.addResistor(at.lowerCathode, ground, r20Ohms);
    equations.addResistor(at.outputNode, at.feedbackNode, r21Ohms);
}

namespace dc {
enum Node : std::size_t {
    rail,
    firstPlate,
    firstCathode,
    secondGrid,
    secondPlate,
    secondCathode,
    upperGrid,
    upperPlate,
    upperCathode,
    outputNode,
    lowerGrid,
    lowerCathode,
    feedbackNode,
    nodeCount
};
} // namespace dc

// Every capacitor open, no signal.
bool solveIdle(double r22Ohms, Solution<dc::nodeCount> &solution) noexcept {
    const AmplifierTerminals terminals{{dc::rail},          {heldNode},        {dc::firstPlate},
                                       {dc::firstCathode},  {dc::secondGrid},  {dc::secondPlate},
                                       {dc::secondCathode}, {dc::upperGrid},   {dc::upperPlate},
                                       {dc::upperCathode},  {dc::outputNode},  {dc::lowerGrid},
                                       {dc::lowerCathode},  {dc::feedbackNode}};
    return solveNodes(solution, [&](auto &equations) {
        addAmplifier(equations, terminals);
        equations.addResistor(supply, terminals.rail, amplifier_values::r16Ohms);
        equations.addResistor(terminals.feedbackNode, ground, r22Ohms);
    });
}

namespace mid_band {
enum Node : std::size_t {
    firstPlate,
    firstCathode,
    secondPlate,
    secondCathode,
    upperPlate,
    upperCathode,
    outputNode,
    lowerCathode,
    nodeCount
};
} // namespace mid_band

using MidBandSolution = Solution<mid_band::nodeCount>;

// C1, C2, C3 and C5 as batteries at their idle voltage (C2 more by c2ShiftVolts), rail and feedback
// node held.
class MidBandCircuit {
  public:
    MidBandCircuit(const std::array<double, dc::nodeCount> &idle, double loadOhms) noexcept
        : idle_(idle), loadOhms_(amplifier_values::midBandLoadOhms(loadOhms)),
          terminals_{{heldNode, idle[dc::rail]},
                     {inputNode},
                     {mid_band::firstPlate},
                     {mid_band::firstCathode},
                     {mid_band::firstPlate, idle[dc::secondGrid] - idle[dc::firstPlate]},
                     {mid_band::secondPlate},
                     {mid_band::secondCathode},
                     {mid_band::secondPlate, idle[dc::upperGrid] - idle[dc::secondPlate]},
                     {mid_band::upperPlate},
                     {mid_band::upperCathode},
                     {mid_band::outputNode},
                     {mid_band::upperPlate, idle[dc::lowerGrid] - idle[dc::upperPlate]},
                     {mid_band::lowerCathode},
                     {heldNode, idle[dc::feedbackNode]}} {}

    [[nodiscard]] bool solveAtIdle(MidBandSolution &solution) const noexcept {
        solution.volts = {idle_[dc::firstPlate],  idle_[dc::firstCathode],
                          idle_[dc::secondPlate], idle_[dc::secondCathode],
                          idle_[dc::upperPlate],  idle_[dc::upperCathode],
                          idle_[dc::outputNode],  idle_[dc::lowerCathode]};
        return solveAt(0.0, 0.0, solution);
    }

    // From the solution one step away, along its slope. C2 charged by c2ShiftVolts more than at
    // idle.
    [[nodiscard]] bool moveTo(double gridVolts, double stepVolts, double c2ShiftVolts,
                              MidBandSolution &solution) const noexcept {
        for (std::size_t i = 0; i < solution.volts.size(); ++i)
            solution.volts[i] += stepVolts * solution.voltsPerInputVolt[i];
        return solveAt(gridVolts, c2ShiftVolts, solution);
    }

  private:
    [[nodiscard]] bool solveAt(double gridVolts, double c2ShiftVolts,
                               MidBandSolution &solution) const noexcept {
        AmplifierTerminals terminals = terminals_;
        terminals.firstGrid.volts = gridVolts;
        terminals.upperGrid.volts -= c2ShiftVolts;
        const Terminal load{mid_band::outputNode, -idle_[dc::outputNode]};
        return solveNodes(solution, [&](auto &equations) {
            addAmplifier(equations, terminals);
            equations.addResistor(load, ground, loadOhms_);
        });
    }

    const std::array<double, dc::nodeCount> &idle_;
    double loadOhms_; // at the output node
    AmplifierTerminals terminals_;
};

AmplifierSmallSignal smallSignalAt(const MidBandSolution &idle) noexcept {
    using namespace amplifier_values;
    const double cathodeVolts = idle.volts[mid_band::firstCathode];
    const auto firstStage =
        plateCurrent(voltageTriode, -cathodeVolts, idle.volts[mid_band::firstPlate] - cathodeVolts);
    const double cathodeOhms = 1.0 / (1.0 / r10Ohms + 1.0 / r11Ohms);
    const double tubeOhms =
        (1.0 + cathodeOhms * (firstStage.gridSiemens + firstStage.plateSiemens)) /
        firstStage.plateSiemens;
    return {(firstStage.gridSiemens + firstStage.plateSiemens) / firstStage.gridSiemens,
            1.0 / (1.0 / r9Ohms + 1.0 / tubeOhms),
            std::abs(idle.voltsPerInputVolt[mid_band::secondPlate] /
                     idle.voltsPerInputVolt[mid_band::firstPlate]),
            idle.nodeOhms[mid_band::outputNode][mid_band::outputNode],
            idle.voltsPerInputVolt[mid_band::firstPlate]};
}

// A mid-band solution as a curve point, as deviations from idle.
class PointReader {
  public:
    PointReader(const std::array<double, dc::nodeCount> &idleVolts,
                const MidBandSolution &idle) noexcept
        : c1Volts_(idleVolts[dc::secondGrid] - idleVolts[dc::firstPlate]),
          c2Volts_(idleVolts[dc::upperGrid] - idleVolts[dc::secondPlate]), idle_(read(idle, 0.0)) {}

    [[nodiscard]] ShiftedCurvePoint operator()(const MidBandSolution &solution,
                                               double c2ShiftVolts) const noexcept {
        const ShiftedCurvePoint point = read(solution, c2ShiftVolts);
        return {{point.output.volts - idle_.output.volts, point.output.slope},
                point.secondGridAmps - idle_.secondGridAmps,
                point.c2Amps - idle_.c2Amps};
    }

  private:
    [[nodiscard]] ShiftedCurvePoint read(const MidBandSolution &solution,
                                         double c2ShiftVolts) const noexcept {
        using namespace amplifier_values;
        const auto &volts = solution.volts;
        const double secondGrid = volts[mid_band::firstPlate] + c1Volts_;
        const double upperGrid = volts[mid_band::secondPlate] + c2Volts_ - c2ShiftVolts;
        return {{volts[mid_band::outputNode], solution.voltsPerInputVolt[mid_band::outputNode]},
                gridCurrent(voltageTriode, secondGrid - volts[mid_band::secondCathode]).amps,
                gridCurrent(outputTriode, upperGrid - volts[mid_band::upperCathode]).amps +
                    (upperGrid - volts[mid_band::outputNode]) / r15Ohms};
    }

    double c1Volts_;
    double c2Volts_;
    ShiftedCurvePoint idle_;
};

// One curve, outwards from start (grid 0), each point starting from its neighbour: the centre,
// then the tail below it. The idle curve has exactly 0 at its middle.
bool fillCurve(const MidBandCircuit &circuit, const PointReader &reader,
               const MidBandSolution &start, double c2ShiftVolts,
               ShiftedCurvePoint *points) noexcept {
    using namespace curve_grid;
    constexpr std::size_t half = centreHalfIntervals;
    constexpr double step = centreStepVolts;
    ShiftedCurvePoint *tail = points + centrePoints;
    points[half] = reader(start, c2ShiftVolts);
    MidBandSolution solution = start;
    for (std::size_t i = 1; i <= half; ++i) {
        if (!circuit.moveTo(static_cast<double>(i) * step, step, c2ShiftVolts, solution))
            return false;
        points[half + i] = reader(solution, c2ShiftVolts);
    }
    solution = start;
    for (std::size_t i = 1; i <= half; ++i) {
        if (!circuit.moveTo(static_cast<double>(i) * -step, -step, c2ShiftVolts, solution))
            return false;
        points[half - i] = reader(solution, c2ShiftVolts);
    }
    tail[tailIntervals] = points[0];
    for (std::size_t i = 1; i <= tailIntervals; ++i) {
        const double gridVolts = -centreReachVolts - static_cast<double>(i) * tailStepVolts;
        if (!circuit.moveTo(gridVolts, -tailStepVolts, c2ShiftVolts, solution))
            return false;
        tail[tailIntervals - i] = reader(solution, c2ShiftVolts);
    }
    // Constant from here on, so the slope has to arrive at 0.
    points[2 * half].output.slope = 0.0;
    tail[0].output.slope = 0.0;
    return true;
}

} // namespace

bool AmplifierCurve::prepare(double r22Ohms, double loadOhms) noexcept {
    if (!(r22Ohms >= amplifier_values::r22MinimumOhms &&
          r22Ohms <= amplifier_values::r22MaximumOhms &&
          loadOhms >= amplifier_values::loadMinimumOhms &&
          loadOhms <= amplifier_values::loadMaximumOhms))
        return false;
    if (solved_ != nullptr && solved_->r22Ohms == r22Ohms && solved_->loadOhms == loadOhms)
        return true;
    solved_ = sharedSolution(r22Ohms, loadOhms);
    points_ = nullptr;
    terms_ = nullptr;
    if (solved_ == nullptr)
        return false;
    idle_ = solved_->idle;
    smallSignal_ = solved_->smallSignal;
    points_ = solved_->points.data();
    terms_ = solved_->terms.data();
    return true;
}

// The curve depends on nothing but R22 and the load, so every curve in the process prepared with
// the same values shares one read-only solution, freed with the last of them.
std::shared_ptr<const AmplifierCurve::Solved>
AmplifierCurve::sharedSolution(double r22Ohms, double loadOhms) noexcept {
    static std::mutex mutex;
    static std::weak_ptr<const Solved> latest;
    const std::lock_guard lock(mutex);
    std::shared_ptr<const Solved> solved = latest.lock();
    if (solved != nullptr && solved->r22Ohms == r22Ohms && solved->loadOhms == loadOhms)
        return solved;
    try {
        auto fresh = std::make_shared<Solved>();
        if (!solve(r22Ohms, loadOhms, *fresh))
            return nullptr;
        latest = fresh;
        return fresh;
    } catch (const std::bad_alloc &) {
        return nullptr;
    }
}

bool AmplifierCurve::solve(double r22Ohms, double loadOhms, Solved &solved) {
    solved.r22Ohms = r22Ohms;
    solved.loadOhms = loadOhms;
    Solution<dc::nodeCount> dcSolution;
    if (!solveIdle(r22Ohms, dcSolution))
        return false;
    const auto &volts = dcSolution.volts;
    solved.idle = {volts[dc::rail],        volts[dc::firstPlate],    volts[dc::firstCathode],
                   volts[dc::secondPlate], volts[dc::secondCathode], volts[dc::upperPlate],
                   volts[dc::outputNode],  volts[dc::lowerCathode],  volts[dc::feedbackNode]};

    const MidBandCircuit circuit(volts, loadOhms);
    MidBandSolution idle;
    if (!circuit.solveAtIdle(idle))
        return false;
    solved.smallSignal = smallSignalAt(idle);

    solved.points.resize(c2ShiftCount * curve_grid::pointsPerCurve);
    const PointReader reader(volts, idle);
    const auto fill = [&](std::size_t shift, MidBandSolution &start) {
        const double shiftVolts =
            lowestC2ShiftVolts + static_cast<double>(shift) * c2ShiftStepVolts;
        return (shift == idleShift || circuit.moveTo(0.0, 0.0, shiftVolts, start)) &&
               fillCurve(circuit, reader, start, shiftVolts,
                         solved.points.data() + shift * curve_grid::pointsPerCurve);
    };
    // Outwards from the idle curve, each curve starting from its neighbour's middle.
    MidBandSolution start = idle;
    for (std::size_t shift = idleShift; shift < c2ShiftCount; ++shift)
        if (!fill(shift, start))
            return false;
    start = idle;
    for (std::size_t shift = idleShift; shift-- > 0;)
        if (!fill(shift, start))
            return false;
    fillTerms(solved);
    return true;
}

void AmplifierCurve::fillTerms(Solved &solved) {
    using namespace curve_grid;
    solved.terms.assign(solved.points.size(), IntervalTerms{});
    for (std::size_t curve = 0; curve < c2ShiftCount; ++curve)
        for (std::size_t i = 0; i + 1 < pointsPerCurve; ++i) {
            const std::size_t at = curve * pointsPerCurve + i;
            const ShiftedCurvePoint &left = solved.points[at];
            const ShiftedCurvePoint &right = solved.points[at + 1];
            const double stepVolts = i < centrePoints ? centreStepVolts : tailStepVolts;
            const double rise = right.output.volts - left.output.volts;
            const double leftRise = left.output.slope * stepVolts;
            const double rightRise = right.output.slope * stepVolts;
            solved.terms[at] = {left.output.volts,
                                leftRise,
                                3.0 * rise - 2.0 * leftRise - rightRise,
                                leftRise + rightRise - 2.0 * rise,
                                left.secondGridAmps,
                                right.secondGridAmps - left.secondGridAmps,
                                left.c2Amps,
                                right.c2Amps - left.c2Amps};
        }
}

} // namespace analog::la_aa
