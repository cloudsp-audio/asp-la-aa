// spec §4 P1: side-chain amplifier V3, HF control, bass lift, panel driver V4.
#include "devices/la-aa/SideChainDrive.h"

#include "devices/la-aa/LevelingAmpValues.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace analog::la_aa {

namespace {

enum Node : std::size_t { cathode, plate, afterC9, nodeS };

constexpr double v3GridSiemens = values::v3AmplificationFactor / values::v3PlateOhms;
constexpr double v4SourceOhms =
    values::r34Ohms * values::v4PlateOhms / (values::r34Ohms + values::v4PlateOhms);

// V4 plate voltage against ground on the R34 load line, cathode and screen held at idle. The plate
// current rises with the plate voltage and the load line falls, so bisection finds the crossing.
double loadLinePlateVolts(double gridVolts) noexcept {
    const double screenVolts = values::v4ScreenVolts - values::v4CathodeVolts;
    const double sharpness = values::v4KneeSharpness;
    const double drive =
        screenVolts / sharpness *
        std::log1p(std::exp(sharpness * (1.0 / values::v4AmplificationFactor +
                                         (gridVolts - values::v4CathodeVolts) / screenVolts)));
    const double amps = 2.0 * std::pow(drive, values::v4Exponent) / values::v4CurrentDivisor;

    double low = values::v4CathodeVolts;
    double high = values::supplyVolts;
    constexpr int halvings = 50;
    for (int i = 0; i < halvings; ++i) {
        const double middle = 0.5 * (low + high);
        const double plateAmps =
            amps * std::atan((middle - values::v4CathodeVolts) / values::v4PlateKneeVolts);
        const double loadAmps = (values::supplyVolts - middle) / values::r34Ohms;
        (plateAmps < loadAmps ? low : high) = middle;
    }
    return 0.5 * (low + high);
}

} // namespace

void SideChainDrive::prepare(double sampleRate) noexcept {
    const double samplePeriod = 1.0 / sampleRate;
    const auto branch = [samplePeriod](double ohms, double farads) {
        return analog::network::makeCompanion({ohms, 0.0, farads}, samplePeriod);
    };
    c8_ = branch(0.0, values::c8Farads);
    c9_ = branch(0.0, values::c9Farads);
    c12_ = branch(0.0, values::c12Farads);
    bassLift_ = branch(values::r30Ohms, values::c6Farads);

    preparePanel(samplePeriod);
    setHfSidechainOhms(r37Ohms_);
}

// C11 feeds the panel capacitance, with R8 across it. V4's source resistance and R8 are far apart,
// so the circuit splits into a low pass near 8 kHz and a high pass near 6 Hz. The low pass has the
// circuit's gain at 0 Hz and at half the sample rate; the trapezoidal rule would give 0 there and
// take light away from the treble.
void SideChainDrive::preparePanel(double samplePeriod) noexcept {
    constexpr double bothFarads = values::c11Farads + values::panelFarads;
    constexpr double dividerGain = values::c11Farads / bothFarads;
    constexpr double cornerRate =
        bothFarads / (v4SourceOhms * values::c11Farads * values::panelFarads);
    lowPassPole_ = std::exp(-cornerRate * samplePeriod);
    const double corner = cornerRate * samplePeriod / std::numbers::pi; // re half the sample rate
    const double topGain = (1.0 + lowPassPole_) * corner / std::sqrt(1.0 + corner * corner);
    lowPassNew_ = 0.5 * dividerGain * (1.0 - lowPassPole_ + topGain);
    lowPassOld_ = 0.5 * dividerGain * (1.0 - lowPassPole_ - topGain);
    const double highPassStep = std::tan(0.5 * samplePeriod / (values::r8Ohms * bothFarads));
    highPassShare_ = highPassStep / (1.0 + highPassStep);
}

double SideChainDrive::panelVolts(State &state, double plateVolts) const noexcept {
    state.lowPassVolts = lowPassNew_ * plateVolts + lowPassOld_ * state.plateVolts +
                         lowPassPole_ * state.lowPassVolts;
    state.plateVolts = plateVolts;
    const double rise = highPassShare_ * (state.lowPassVolts - state.slowVolts);
    const double slow = state.slowVolts + rise;
    state.slowVolts = slow + rise;
    return state.lowPassVolts - slow;
}

// Nodal equations of the V3 stage with every triode current written as
// (mu (grid - cathode) + plate - cathode) / rp.
void SideChainDrive::setHfSidechainOhms(double r37Ohms) noexcept {
    r37Ohms_ = std::clamp(r37Ohms, values::r37MinimumOhms, values::r37MaximumOhms);
    const double r37Siemens = 1.0 / r37Ohms_ + c12_.conductance;
    const double triodeSiemens = 1.0 / values::v3PlateOhms;
    const double cathodeSiemens = triodeSiemens + v3GridSiemens;

    analog::math::SquareMatrix<4> siemens{};
    siemens[cathode][cathode] = 1.0 / values::r31Ohms + c8_.conductance + cathodeSiemens;
    siemens[cathode][plate] = -triodeSiemens;
    siemens[plate][cathode] = -cathodeSiemens;
    siemens[plate][plate] = 1.0 / values::r33Ohms + triodeSiemens + c9_.conductance;
    siemens[plate][afterC9] = -c9_.conductance;
    siemens[afterC9][plate] = -c9_.conductance;
    siemens[afterC9][afterC9] = c9_.conductance + r37Siemens;
    siemens[afterC9][nodeS] = -r37Siemens;
    siemens[nodeS][afterC9] = -r37Siemens;
    siemens[nodeS][nodeS] = r37Siemens + 1.0 / values::r3Ohms + bassLift_.conductance;
    // Never singular: every node has a resistive path to ground and the triode's feedback through
    // its cathode is negative.
    [[maybe_unused]] const bool inverted = analog::math::invert(siemens, nodeOhms_);
}

const SideChainDrive::V4Table &SideChainDrive::sharedV4Table() noexcept {
    static const V4Table table = buildV4Table();
    return table;
}

// Plate voltage as a deviation from idle. Idle sits exactly on an entry, so 0 V in gives 0 V out.
SideChainDrive::V4Table SideChainDrive::buildV4Table() noexcept {
    V4Table table{};
    const double idleVolts = loadLinePlateVolts(0.0);
    for (std::size_t i = 0; i < table.size(); ++i) {
        const double gridVolts =
            static_cast<double>(i) / tableStepsPerVolt - static_cast<double>(tableHalfRangeVolts);
        table[i] = loadLinePlateVolts(gridVolts) - idleVolts;
    }
    return table;
}

double SideChainDrive::v4PlateVolts(double gridVolts) const noexcept {
    const V4Table &table = *v4Table_;
    const double position = (gridVolts + tableHalfRangeVolts) * tableStepsPerVolt;
    if (!(position > 0.0)) // also catches NaN, which must not become an index
        return table.front();
    if (position >= static_cast<double>(tableIntervals))
        return table.back();
    const auto index = static_cast<std::size_t>(position);
    const double fraction = position - static_cast<double>(index);
    return table[index] + fraction * (table[index + 1] - table[index]);
}

double SideChainDrive::processSample(State &state, double wiperVolts,
                                     double r3Share) const noexcept {
    const auto historyAmps = [](const analog::network::SeriesRlcCompanion &branch,
                                const analog::network::SeriesRlcState &branchState) {
        return branch.conductance * analog::network::historyVolts(branch, branchState);
    };
    const double gridAmps = v3GridSiemens * wiperVolts;
    const double c9Amps = historyAmps(c9_, state.c9);
    const double c12Amps = historyAmps(c12_, state.c12);
    const std::array<double, 4> amps{gridAmps + historyAmps(c8_, state.c8), c9Amps - gridAmps,
                                     c12Amps - c9Amps,
                                     historyAmps(bassLift_, state.bassLift) - c12Amps};
    std::array<double, 4> volts{};
    for (std::size_t row = 0; row < volts.size(); ++row)
        for (std::size_t column = 0; column < amps.size(); ++column)
            volts[row] += nodeOhms_[row][column] * amps[column];

    analog::network::advance(c8_, state.c8, volts[cathode]);
    analog::network::advance(c9_, state.c9, volts[plate] - volts[afterC9]);
    analog::network::advance(c12_, state.c12, volts[afterC9] - volts[nodeS]);
    analog::network::advance(bassLift_, state.bassLift, volts[nodeS]);

    return panelVolts(state, v4PlateVolts(r3Share * volts[nodeS]));
}

} // namespace analog::la_aa
