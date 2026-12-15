#include "VuMeter.h"

#include <algorithm>
#include <cmath>

namespace analog::leveler {

namespace {

const juce::Rectangle<int> windowOnPlate{416, 76, 168, 80};
const juce::Point<float> pivotOnPlate{500.0f, 208.0f};

// Black laid over the face and the needle with the lamp off.
constexpr float lampOffOpacity = 0.45f;

// Fitted to the tick marks of meter_plate.svg: -20, -10, -3, 0 and +3 all lie within 0.4 degrees.
constexpr double leftEndDegrees = -45.5;
constexpr double degreesToZeroVu = 64.4;
constexpr double maxDeflection = 1.45;

// A sudden 0 VU reads 99 % after 300 ms and overshoots by 1.3 % (IEC 60268-17). For an averaged
// reading the needle alone takes 265 ms, so that with the averaging the whole chain takes 300 ms.
constexpr double damping = 0.81;
constexpr double naturalFrequency = 13.42;        // radians per second
constexpr double averagedNaturalFrequency = 15.3; // radians per second
constexpr double longestStepSeconds = 0.002;
constexpr double longestGapSeconds = 0.25;

constexpr double restTolerance = 1.0e-4;
constexpr float visibleDegrees = 0.05f;

} // namespace

VuMeter::VuMeter(const LevelerArt &art) : art_(art) {
    setInterceptsMouseClicks(false, false);
    setBounds(windowOnPlate);
    drawnDegrees_ = needleDegrees();
}

void VuMeter::follow(double deflection, bool averaged) {
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double elapsed = (now - lastFollowMs_) / 1000.0;
    lastFollowMs_ = now;
    advance(std::clamp(deflection, 0.0, maxDeflection), std::clamp(elapsed, 0.0, longestGapSeconds),
            averaged ? averagedNaturalFrequency : naturalFrequency);
    repaintIfMoved();
}

void VuMeter::jumpTo(double deflection) {
    position_ = std::clamp(deflection, 0.0, maxDeflection);
    velocity_ = 0.0;
    repaintIfMoved();
}

void VuMeter::setLamp(bool on) {
    if (on == lampOn_)
        return;
    lampOn_ = on;
    darkness_.fadeTo(on ? 0.0 : 1.0);
    repaint();
}

void VuMeter::advance(double target, double seconds, double frequency) {
    if (std::abs(target - position_) < restTolerance && std::abs(velocity_) < restTolerance) {
        position_ = target;
        velocity_ = 0.0;
        return;
    }
    const int steps = std::max(1, static_cast<int>(std::ceil(seconds / longestStepSeconds)));
    const double step = seconds / steps;
    for (int i = 0; i < steps; ++i) {
        velocity_ +=
            step * frequency * (frequency * (target - position_) - 2.0 * damping * velocity_);
        position_ += step * velocity_;
    }
}

float VuMeter::needleDegrees() const {
    return static_cast<float>(leftEndDegrees + degreesToZeroVu * position_);
}

void VuMeter::repaintIfMoved() {
    if (std::abs(needleDegrees() - drawnDegrees_) < visibleDegrees)
        return;
    drawnDegrees_ = needleDegrees();
    repaint();
}

void VuMeter::paint(juce::Graphics &graphics) {
    art_.drawPart(graphics, LevelerArt::Part::Needle, pivotOnPlate - getPosition().toFloat(),
                  drawnDegrees_);
    const auto dark = static_cast<float>(darkness_.drawn(lampOn_ ? 0.0 : 1.0));
    if (dark > 0.0f)
        graphics.fillAll(juce::Colours::black.withAlpha(dark * lampOffOpacity));
}

} // namespace analog::leveler
