#include "ParameterLink.h"

#include <utility>

namespace analog::leveler {

ParameterLink::ParameterLink(juce::RangedAudioParameter &parameter, std::function<void()> onChange)
    : parameter_(parameter), onChange_(std::move(onChange)),
      value_(parameter.convertFrom0to1(parameter.getValue())),
      attachment_(parameter, [this](float value) {
          value_ = value;
          onChange_();
      }) {}

void ParameterLink::setDuringGesture(float value) {
    attachment_.setValueAsPartOfGesture(value);
    readBack();
}

void ParameterLink::setAsCompleteGesture(float value) {
    attachment_.setValueAsCompleteGesture(value);
    readBack();
}

// The attachment ignores callbacks caused by its own writes, and the parameter may have snapped the
// value to a step.
void ParameterLink::readBack() {
    value_ = parameter_.convertFrom0to1(parameter_.getValue());
    onChange_();
}

} // namespace analog::leveler
