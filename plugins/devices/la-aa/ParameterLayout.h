#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace analog::la_aa::shell {

constexpr const char *peakReductionId = "peak_reduction";
constexpr const char *gainId = "gain";
constexpr const char *modeId = "mode";
constexpr const char *sidechainHfId = "sidechain_hf";
constexpr const char *bypassId = "x_bypass";
constexpr const char *inTrimId = "x_trim_in";
constexpr const char *outTrimId = "x_trim_out";
constexpr const char *mixId = "x_mix";

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace analog::la_aa::shell
