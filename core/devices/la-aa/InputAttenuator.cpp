// spec §4 S1 (input transformer) and S2 (R5, R6, R7, R1, R2 and the cell).
#include "devices/la-aa/InputAttenuator.h"

#include "components/transformer/TransformerSourceBranch.h"
#include "devices/la-aa/LevelingAmpValues.h"

#include <cmath>
#include <limits>

namespace analog::la_aa {

namespace {

constexpr double parallel(double a, double b) noexcept { return a * b / (a + b); }

// What the dark unit in LIMIT puts across the secondary and shows at its input terminals.
constexpr double darkCellNodeOhms = values::r7Ohms + values::r1Ohms;
constexpr double darkTapOhms = parallel(values::r2Ohms, darkCellNodeOhms);
constexpr double darkLoadOhms = parallel(values::r5Ohms, values::r6Ohms + darkTapOhms);
constexpr double darkInputOhms =
    values::inputPrimaryOhms + darkLoadOhms / (values::inputTurnsRatio * values::inputTurnsRatio);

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

double InputAttenuator::darkMidbandGain() noexcept {
    const double secondary =
        darkLoadOhms / (values::inputTurnsRatio * darkInputOhms); // ratio * load / (ratio^2 * in)
    const double tap = darkTapOhms / (values::r6Ohms + darkTapOhms);
    return secondary * tap * values::r1Ohms / darkCellNodeOhms;
}

} // namespace analog::la_aa
