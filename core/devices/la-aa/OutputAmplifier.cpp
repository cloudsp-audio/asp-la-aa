// spec §4 S3 to S5: feedback loop of the line amplifier, C5 and the output transformer T2.
#include "devices/la-aa/OutputAmplifier.h"

#include "devices/la-aa/AmplifierValues.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace analog::la_aa {

namespace {

namespace parts = amplifier_values;

constexpr double parallel(double firstOhms, double secondOhms) noexcept {
    return firstOhms * secondOhms / (firstOhms + secondOhms);
}

// Keeps the amplifier out of the uneven clipping that moves its bias. The slope has no step at the
// start.
double limited(double volts) noexcept {
    const parts::LimiterSide &side =
        volts > 0.0 ? parts::limiterAboveZero : parts::limiterBelowZero;
    const double overVolts = std::abs(volts) - side.startVolts;
    if (overVolts <= 0.0)
        return volts;
    const double roomVolts = side.topVolts - side.startVolts;
    return std::copysign(side.startVolts + roomVolts * std::tanh(overVolts / roomVolts), volts);
}

} // namespace

bool OutputAmplifier::prepare(double r22Ohms, double sampleRate, double loadOhms,
                              double c4Farads) noexcept {
    constexpr double lowestSampleRate = 44100.0;
    constexpr double highestSampleRate = 12288000.0; // 16x oversampling at a 768 kHz host
    if (!(sampleRate >= lowestSampleRate && sampleRate <= highestSampleRate) ||
        !(c4Farads >= parts::c4MinimumFarads && c4Farads <= parts::c4MaximumFarads) ||
        !curve_.prepare(r22Ohms, loadOhms))
        return false;

    constexpr double anywhereBeyondVolts = 1.0e3;
    lowestCurveVolts_ = curve_.at(-anywhereBeyondVolts).volts;
    highestCurveVolts_ = curve_.at(anywhereBeyondVolts).volts;
    for (std::size_t i = 0; i < AmplifierCurve::c2ShiftCount; ++i) {
        const double shift = AmplifierCurve::lowestC2ShiftVolts +
                             static_cast<double>(i) * AmplifierCurve::c2ShiftStepVolts;
        lowestCurveVolts_ =
            std::min(lowestCurveVolts_, curve_.at(-anywhereBeyondVolts, shift).output.volts);
        highestCurveVolts_ =
            std::max(highestCurveVolts_, curve_.at(anywhereBeyondVolts, shift).output.volts);
    }
    idleSlope_ = curve_.at(0.0).slope;
    constexpr double relativeStep = 1.0e-5;
    lastStepVolts_ = relativeStep * (highestCurveVolts_ - lowestCurveVolts_);

    const AmplifierSmallSignal &small = curve_.smallSignal();
    const double halfPeriod = 0.5 / sampleRate;

    // spec S4: output node -> R21 -> node N (R22) -> R11 -> first cathode (R10).
    const double feedbackNodeOhms = parallel(r22Ohms, parts::r11Ohms + parts::r10Ohms);
    const double feedbackShare = feedbackNodeOhms / (feedbackNodeOhms + parts::r21Ohms) *
                                 parts::r10Ohms / (parts::r10Ohms + parts::r11Ohms);
    const double gridVoltsPerOutputVolt = small.feedbackWeight * feedbackShare;
    const double loopGain = idleSlope_ * gridVoltsPerOutputVolt;

    // spec S3: C1 between the first plate and R12, as a high-pass with unit gain at mid-band.
    const double c1Rate = 1.0 / (parts::c1Farads * (small.firstStageOhms + parts::r12Ohms));
    c1Share_ = 1.0 / (1.0 + c1Rate * halfPeriod);
    c1Step_ = 2.0 * c1Rate * halfPeriod;
    feedback_ = gridVoltsPerOutputVolt * c1Share_;
    c2VoltsPerAmp_ = 1.0 / (parts::c2Farads * sampleRate);

    // spec S5: C5, primary resistance, then the inductance across the reflected load.
    const double midBandOhms = parts::midBandLoadOhms(loadOhms);
    const double reflectedLoadOhms = midBandOhms - parts::outputPrimaryOhms;
    terminalShare_ = loadOhms / (loadOhms + parts::outputSecondaryOhms) / parts::outputTurnsRatio /
                     parts::amplifierDrive;
    const double c5Ohms = halfPeriod / parts::c5Farads;
    const double inductorSiemens = halfPeriod / parts::outputPrimaryHenries;
    windingOhms_ = 1.0 / (inductorSiemens + 1.0 / reflectedLoadOhms);
    branchSiemens_ = 1.0 / (c5Ohms + parts::outputPrimaryOhms + windingOhms_);
    c5Step_ = 2.0 * c5Ohms;
    inductorStep_ = 2.0 * inductorSiemens;
    // The curve already carries the mid-band load, so only the difference loads the node.
    outputOhms_ = small.outputOhms;
    nodeLoad_ = 1.0 + outputOhms_ * (branchSiemens_ - 1.0 / midBandOhms);
    perNodeLoad_ = 1.0 / nodeLoad_;
    idleGuessScale_ = 1.0 / (nodeLoad_ + idleSlope_ * feedback_);

    prepareTreble(loopGain, r22Ohms, c4Farads, sampleRate);

    // Slow modes: the ring of C5 with the T2 inductance, C1 slowed down by the loop, and C2. C2
    // recharges through R15, which the upper triode bootstraps, so it is far slower than its parts
    // suggest. Its rate with C1 settled (first grid at idle), from the curves next to idle; the
    // slower side.
    double c2Rate = std::numeric_limits<double>::infinity();
    for (const double shift : {-AmplifierCurve::c2ShiftStepVolts, AmplifierCurve::c2ShiftStepVolts})
        c2Rate = std::min(c2Rate, -curve_.at(0.0, shift).c2Amps / (shift * parts::c2Farads));
    if (!(c2Rate > 0.0))
        return false;
    const double sourceOhms = parts::outputPrimaryOhms + outputOhms_ / (1.0 + loopGain);
    const double ringSeconds =
        2.0 * parts::outputPrimaryHenries * parts::c5Farads * (sourceOhms + reflectedLoadOhms) /
        (parts::outputPrimaryHenries + parts::c5Farads * sourceOhms * reflectedLoadOhms);
    const double c1Seconds = (1.0 + loopGain) / c1Rate;
    const double timeConstantsPer120Db = 6.0 * std::numbers::ln10;
    normalTailSeconds_ = timeConstantsPer120Db * std::max(ringSeconds, c1Seconds);
    // Only grid current moves C2, and its offset starts at least 60 dB under the output that drove
    // it [SIM-1], so 60 dB of decay are left.
    const double timeConstantsPer60Db = 3.0 * std::numbers::ln10;
    tailSeconds_ = std::max(normalTailSeconds_, timeConstantsPer60Db / c2Rate);
    return true;
}

// The closed-loop effect of C4 and of the second stage's grid-plate capacitance, as a filter in
// front of the loop: inside it, the trapezoidal rule would pull their poles near 97 kHz into the
// audio band at 44.1 and 48 kHz. Poles mapped by z = exp(s T); the zero makes the gain exact at
// 0 Hz and at matchHz.
void OutputAmplifier::prepareTreble(double loopGain, double r22Ohms, double c4Farads,
                                    double sampleRate) noexcept {
    constexpr double matchHz = 18000.0;
    const AmplifierSmallSignal &small = curve_.smallSignal();
    const double c4Seconds =
        c4Farads * parallel(parts::r21Ohms, parallel(r22Ohms, parts::r11Ohms + parts::r10Ohms));
    const double millerSeconds = parts::gridPlateFarads * (1.0 + small.secondStageGain) *
                                 parallel(small.firstStageOhms, parts::r12Ohms);
    // S(s) = (1 + s c4Seconds) / (1 + s damping + s^2 inertia)
    const double damping = (c4Seconds + millerSeconds) / (1.0 + loopGain);
    const double inertia = c4Seconds * millerSeconds / (1.0 + loopGain);

    // A complex pole pair for every value allowed: the two corners lie within a factor of 9, the
    // worst at the lowest C4, and the loop gain is above 3.
    const double decay = 0.5 * damping / inertia;
    const double ring = std::sqrt(1.0 / inertia - decay * decay);
    const double radius = std::exp(-decay / sampleRate);
    trebleA1_ = -2.0 * radius * std::cos(ring / sampleRate);
    trebleA2_ = radius * radius;

    const double omega = 2.0 * std::numbers::pi * matchHz;
    const double analogReal = 1.0 - omega * omega * inertia;
    const double analogPower = (1.0 + omega * omega * c4Seconds * c4Seconds) /
                               (analogReal * analogReal + omega * omega * damping * damping);
    const double angle = omega / sampleRate;
    const double digitalReal =
        1.0 + trebleA1_ * std::cos(angle) + trebleA2_ * std::cos(2.0 * angle);
    const double digitalImaginary = trebleA1_ * std::sin(angle) + trebleA2_ * std::sin(2.0 * angle);
    const double digitalPower = digitalReal * digitalReal + digitalImaginary * digitalImaginary;
    const double sum = 1.0 + trebleA1_ + trebleA2_;
    const double lift = (analogPower * digitalPower / (sum * sum) - 1.0) / (1.0 - std::cos(angle));
    trebleB0_ = 0.5 * sum * (1.0 + std::sqrt(1.0 + 2.0 * lift));
    trebleB1_ = sum - trebleB0_;
}

double OutputAmplifier::applyTreble(State &state, double volts) const noexcept {
    const double out = trebleB0_ * volts + state.treble1;
    state.treble1 = trebleB1_ * volts - trebleA1_ * out + state.treble2;
    state.treble2 = -trebleA2_ * out;
    return out;
}

// Newton inside a bracket. The curve never falls and nodeLoad_ is at least 1, so there is one root
// and it lies where the curve's two ends put it. It starts on the tangent at the previous sample's
// solved point.
OutputAmplifier::Lane OutputAmplifier::beginLane(State &state, double wiperVolts) const noexcept {
    Lane lane{};
    lane.gridVolts =
        (applyTreble(state, parts::amplifierDrive * limited(wiperVolts)) - state.c1Volts) *
        c1Share_;
    // Current into C5 = branchSiemens_ * node + historyAmps.
    lane.historyAmps = branchSiemens_ * (windingOhms_ * state.inductorAmps - state.c5Volts);
    lane.sourceVolts = outputOhms_ * lane.historyAmps;
    lane.slice = curve_.sliceAt(state.c2ShiftVolts);
    lane.low = (lowestCurveVolts_ - lane.sourceVolts) * perNodeLoad_;
    lane.high = (highestCurveVolts_ - lane.sourceVolts) * perNodeLoad_;
    const double slope = idleSlope_ + state.lastSlopeOverIdle;
    const double guess = (state.lastOutputVolts + slope * (lane.gridVolts - state.lastCurveVolts) -
                          lane.sourceVolts) *
                         (idleGuessScale_ + state.lastGuessScaleOverIdle);
    lane.node = std::clamp(guess, lane.low, lane.high);
    lane.lastError = std::numeric_limits<double>::infinity();
    return lane;
}

bool OutputAmplifier::stepLane(Lane &lane) const noexcept {
    lane.pointCurveVolts = lane.gridVolts - feedback_ * lane.node;
    lane.pointSpot = AmplifierCurve::spotOf(lane.pointCurveVolts);
    lane.point = curve_.at(lane.slice, lane.pointSpot);
    const CurvePoint &point = lane.point.output;
    const double error = nodeLoad_ * lane.node + lane.sourceVolts - point.volts;
    (error > 0.0 ? lane.high : lane.low) = lane.node;
    double next = lane.node - error / (nodeLoad_ + feedback_ * point.slope);
    // Newton alone can bounce between a flat end and the knee and stop far from the root, so it
    // bisects also when the error has not halved.
    const bool slow = std::abs(error) > 0.5 * lane.lastError;
    lane.lastError = std::abs(error);
    if (slow || !(next >= lane.low && next <= lane.high))
        next = 0.5 * (lane.low + lane.high);
    const double step = std::abs(next - lane.node);
    lane.node = next;
    return step <= lastStepVolts_;
}

// The last evaluation lies up to one stop step from the root. It is moved there along its own
// slopes, which leaves an error of the order of the step squared.
double OutputAmplifier::finishLane(State &state, const Lane &lane) const noexcept {
    const double node = lane.node;
    const double curveVolts = lane.gridVolts - feedback_ * node;
    const double shift = curveVolts - lane.pointCurveVolts;
    const AmplifierCurve::CurrentRates rates = curve_.ratesAt(lane.slice, lane.pointSpot);
    ShiftedCurvePoint point = lane.point;
    point.output.volts += point.output.slope * shift;
    point.c2Amps += rates.c2Amps * shift;
    state.lastCurveVolts = curveVolts;
    state.lastOutputVolts = point.output.volts;
    state.lastSlopeOverIdle = point.output.slope - idleSlope_;
    state.lastGuessScaleOverIdle =
        1.0 / (nodeLoad_ + point.output.slope * feedback_) - idleGuessScale_;
    // The second stage's grid current would charge C1 too. Left out, FITTED to the software model:
    // its slow swing after loud sound is smaller than the circuit's.
    state.c1Volts += c1Step_ * curveVolts;
    // C2 stays within the solved curves.
    constexpr double highestShift =
        AmplifierCurve::lowestC2ShiftVolts +
        static_cast<double>(AmplifierCurve::c2ShiftCount - 1) * AmplifierCurve::c2ShiftStepVolts;
    state.c2ShiftVolts = std::clamp(state.c2ShiftVolts + c2VoltsPerAmp_ * point.c2Amps,
                                    AmplifierCurve::lowestC2ShiftVolts, highestShift);
    const double branchAmps = branchSiemens_ * node + lane.historyAmps;
    const double windingVolts = windingOhms_ * (branchAmps - state.inductorAmps);
    state.c5Volts += c5Step_ * branchAmps;
    state.inductorAmps += inductorStep_ * windingVolts;
    return terminalShare_ * windingVolts;
}

double OutputAmplifier::processSample(State &state, double wiperVolts) const noexcept {
    Lane lane = beginLane(state, wiperVolts);
    bool done = false;
    for (int i = 0; i < maxIterations && !done; ++i)
        done = stepLane(lane);
    if (!done)
        ++state.fallbackCount;
    return finishLane(state, lane);
}

std::array<double, 2> OutputAmplifier::processPair(State &left, State &right, double leftWiperVolts,
                                                   double rightWiperVolts) const noexcept {
    Lane leftLane = beginLane(left, leftWiperVolts);
    Lane rightLane = beginLane(right, rightWiperVolts);
    bool leftDone = false;
    bool rightDone = false;
    for (int i = 0; i < maxIterations && !(leftDone && rightDone); ++i) {
        if (!leftDone)
            leftDone = stepLane(leftLane);
        if (!rightDone)
            rightDone = stepLane(rightLane);
    }
    if (!leftDone)
        ++left.fallbackCount;
    if (!rightDone)
        ++right.fallbackCount;
    return {finishLane(left, leftLane), finishLane(right, rightLane)};
}

} // namespace analog::la_aa
