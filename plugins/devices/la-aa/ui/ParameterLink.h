#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace analog::leveler {

// One control's view of a host parameter, in the parameter's own units.
class ParameterLink {
  public:
    ParameterLink(juce::RangedAudioParameter &parameter, std::function<void()> onChange);
    ParameterLink(const ParameterLink &) = delete;
    ParameterLink &operator=(const ParameterLink &) = delete;

    float value() const { return value_; }
    float defaultValue() const { return parameter_.convertFrom0to1(parameter_.getDefaultValue()); }
    float minimum() const { return parameter_.getNormalisableRange().start; }
    float maximum() const { return parameter_.getNormalisableRange().end; }
    juce::RangedAudioParameter &parameter() const { return parameter_; }

    void beginGesture() { attachment_.beginGesture(); }
    void setDuringGesture(float value);
    void endGesture() { attachment_.endGesture(); }
    void setAsCompleteGesture(float value);

  private:
    void readBack();

    juce::RangedAudioParameter &parameter_;
    std::function<void()> onChange_;
    float value_;
    juce::ParameterAttachment attachment_;
};

} // namespace analog::leveler
