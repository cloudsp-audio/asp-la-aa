#include "LevelerControls.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace analog::leveler {

namespace {

constexpr int canvasSize = 80;
constexpr int dragStartPixels = 5;

constexpr float wheelStepFraction = 0.01f;
constexpr double snapFraction = 0.1;

constexpr juce::Point<int> leverHitSize{36, 60};
constexpr float leverUpDegrees = 180.0f; // the artwork shows the lever down
constexpr int leverDragPixels = 6;

constexpr int selectorHitDiameter = 80;
constexpr float selectorStopDegrees = 45.0f;
// The Pullteq selectors' 30 degrees per stop sets the shared turning speed.
constexpr double selectorStepAngleRatio = selectorStopDegrees / 30.0;
constexpr float selectorPixelsPerStop = 30.0f;

int wheelDirection(const juce::MouseWheelDetails &wheel) {
    if (wheel.deltaY == 0.0f)
        return 0;
    return (wheel.deltaY > 0.0f) != wheel.isReversed ? 1 : -1;
}

} // namespace

PanelControl::PanelControl(const LevelerArt &art, juce::Point<int> centre, juce::Point<int> hitSize,
                           ReadoutCallback readout)
    : art_(art), hitSize_(hitSize), readout_(std::move(readout)) {
    setBounds(juce::Rectangle<int>(canvasSize, canvasSize).withCentre(centre));
}

// An ellipse: a circle for the round parts, and the outline of the lever for a switch.
bool PanelControl::hitTest(int x, int y) {
    const float fromCentreX = (x - canvasSize / 2.0f) / (hitSize_.x / 2.0f);
    const float fromCentreY = (y - canvasSize / 2.0f) / (hitSize_.y / 2.0f);
    return std::hypot(fromCentreX, fromCentreY) <= 1.0f;
}

void PanelControl::refreshReadout() {
    if (pressed_ || isMouseOver())
        showReadout();
}

void PanelControl::hideReadoutUnlessInUse() {
    if (!pressed_ && !isMouseOver())
        readout_(*this, {});
}

void PanelControl::drawPart(juce::Graphics &graphics, LevelerArt::Part part, float degrees) const {
    art_.drawPart(graphics, part, {canvasSize / 2.0f, canvasSize / 2.0f}, degrees);
}

DialKnob::DialKnob(const LevelerArt &art, juce::Point<int> centre, int hitDiameter,
                   ReadoutCallback readout, TypeInCallback typeIn,
                   juce::RangedAudioParameter &parameter, Look look)
    : PanelControl(art, centre, {hitDiameter, hitDiameter}, std::move(readout)),
      typeIn_(std::move(typeIn)), look_(look),
      motion_(*this, parameter.convertFrom0to1(parameter.getValue())),
      link_(parameter, [this] { valueChanged(); }) {}

// The editor can close in the middle of a drag; the host must still see the gesture end.
DialKnob::~DialKnob() {
    if (dragging_)
        link_.endGesture();
}

// Jumps that do not come from the hand (automation, a reset) are drawn as a short glide.
void DialKnob::valueChanged() {
    const bool byHand = (dragging_ && !gesture_->holdsDefault()) || wheeling_;
    motion_.followContinuous(link_.value(), range(), byHand);
    repaint();
    refreshReadout();
}

// Whole-number parameters read without a decimal.
juce::String DialKnob::readoutText() const {
    const bool wholeSteps = link_.parameter().getNormalisableRange().interval >= 1.0f;
    return juce::String(link_.value(), wholeSteps ? 0 : 1);
}

void DialKnob::paint(juce::Graphics &graphics) {
    const auto shown = static_cast<float>(motion_.drawn(link_.value()));
    if (look_.still)
        drawPart(graphics, *look_.still, 0.0f);
    drawPart(graphics, look_.turning,
             look_.startDegrees + (shown - link_.minimum()) / range() * look_.turnDegrees);
}

void DialKnob::mouseDown(const juce::MouseEvent &event) {
    if (event.mods.isPopupMenu())
        return;
    if (event.getNumberOfClicks() > 1) {
        typeIn_(*this);
        return;
    }
    pressed_ = true;
    gesture_.emplace(topbar::KnobGesture::Config{link_.minimum(), link_.maximum(),
                                                 link_.defaultValue(), range() * snapFraction},
                     event.mods);
}

void DialKnob::mouseDrag(const juce::MouseEvent &event) {
    if (!gesture_)
        return;
    const auto modifiers = topbar::KnobGesture::liveModifiers();
    if (!dragging_) {
        if (event.getDistanceFromDragStart() < dragStartPixels)
            return;
        dragging_ = true;
        link_.beginGesture();
        gesture_->begin(link_.value(), static_cast<float>(event.getMouseDownY()), modifiers);
    }
    link_.setDuringGesture(static_cast<float>(gesture_->drag(event.position.y, modifiers)));
}

void DialKnob::modifierKeysChanged(const juce::ModifierKeys &modifiers) {
    if (dragging_)
        link_.setDuringGesture(static_cast<float>(gesture_->refresh(modifiers)));
}

void DialKnob::mouseUp(const juce::MouseEvent &event) {
    if (dragging_)
        link_.endGesture();
    else if (gesture_ && gesture_->isResetClick(event.mods))
        link_.setAsCompleteGesture(link_.defaultValue());
    dragging_ = false;
    pressed_ = false;
    gesture_.reset();
    hideReadoutUnlessInUse();
}

void DialKnob::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel) {
    const int direction = wheelDirection(wheel);
    if (direction == 0 || dragging_)
        return;
    const juce::ScopedValueSetter<bool> byWheel(wheeling_, true);
    link_.setAsCompleteGesture(
        std::clamp(link_.value() + static_cast<float>(direction) * range() * wheelStepFraction,
                   link_.minimum(), link_.maximum()));
}

ToggleSwitch::ToggleSwitch(const LevelerArt &art, juce::Point<int> centre, ReadoutCallback readout,
                           juce::RangedAudioParameter &parameter, Positions positions)
    : PanelControl(art, centre, leverHitSize, std::move(readout)), positions_(std::move(positions)),
      link_(parameter, [this] {
          repaint();
          refreshReadout();
      }) {}

ToggleSwitch::~ToggleSwitch() {
    if (pressed_)
        link_.endGesture();
}

void ToggleSwitch::paint(juce::Graphics &graphics) {
    drawPart(graphics, LevelerArt::Part::Switch, isUp() ? leverUpDegrees : 0.0f);
}

juce::String ToggleSwitch::readoutText() const {
    return isUp() ? positions_.upText : positions_.downText;
}

void ToggleSwitch::setUp(bool up) {
    if (up != isUp())
        link_.setDuringGesture(up ? positions_.upValue : 1.0f - positions_.upValue);
}

void ToggleSwitch::mouseDown(const juce::MouseEvent &event) {
    if (event.mods.isPopupMenu())
        return;
    pressed_ = true;
    dragged_ = false;
    link_.beginGesture();
}

void ToggleSwitch::mouseDrag(const juce::MouseEvent &event) {
    const int movedDown = event.getDistanceFromDragStartY();
    if (!pressed_ || std::abs(movedDown) <= leverDragPixels)
        return;
    dragged_ = true;
    setUp(movedDown < 0);
}

void ToggleSwitch::mouseUp(const juce::MouseEvent &event) {
    if (!pressed_)
        return;
    if (!dragged_ && event.getDistanceFromDragStart() <= leverDragPixels)
        setUp(!isUp());
    link_.endGesture();
    pressed_ = false;
    hideReadoutUnlessInUse();
}

MeterSelector::MeterSelector(const LevelerArt &art, juce::Point<int> centre,
                             ReadoutCallback readout, juce::AudioProcessorValueTreeState &state)
    : PanelControl(art, centre, {selectorHitDiameter, selectorHitDiameter}, std::move(readout)),
      state_(state), view_(readMeterView(state)), motion_(*this, static_cast<double>(view_)) {}

void MeterSelector::show(MeterView view) {
    if (view == view_)
        return;
    view_ = view;
    motion_.followStepped(static_cast<double>(view_), selectorStepAngleRatio);
    repaint();
    refreshReadout();
}

void MeterSelector::choose(int position) {
    const auto view = static_cast<MeterView>(std::clamp(position, 0, meterViewCount - 1));
    if (view == view_)
        return;
    storeMeterView(state_, view);
    show(view);
}

void MeterSelector::paint(juce::Graphics &graphics) {
    const double stop = motion_.drawn(static_cast<double>(view_));
    drawPart(graphics, LevelerArt::Part::Knob,
             static_cast<float>(stop - static_cast<double>(MeterView::GainReduction)) *
                 selectorStopDegrees);
}

void MeterSelector::mouseDown(const juce::MouseEvent &event) {
    if (event.mods.isPopupMenu())
        return;
    if (event.mods.isAltDown()) {
        choose(static_cast<int>(defaultMeterView));
        return;
    }
    pressed_ = true;
    positionAtPress_ = static_cast<int>(view_);
}

void MeterSelector::mouseDrag(const juce::MouseEvent &event) {
    if (!pressed_)
        return;
    if (event.getDistanceFromDragStart() < dragStartPixels)
        return;
    const auto movedUp = static_cast<float>(-event.getDistanceFromDragStartY());
    choose(positionAtPress_ + juce::roundToInt(movedUp / selectorPixelsPerStop));
}

void MeterSelector::mouseUp(const juce::MouseEvent &) {
    pressed_ = false;
    hideReadoutUnlessInUse();
}

void MeterSelector::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel) {
    const int direction = wheelDirection(wheel);
    if (direction != 0)
        choose(static_cast<int>(view_) + direction);
}

} // namespace analog::leveler
