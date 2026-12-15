#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace analog::leveler {

// What the meter shows, in the order of the selector's positions. A view setting: it is saved with
// the plugin state as a property of the state tree, and is not a host parameter.
enum class MeterView { OutputPlus10, GainReduction, OutputPlus4 };

inline constexpr int meterViewCount = 3;
inline constexpr MeterView defaultMeterView = MeterView::GainReduction;

MeterView readMeterView(const juce::AudioProcessorValueTreeState &state);
// Also tells the host that the project has changed.
void storeMeterView(juce::AudioProcessorValueTreeState &state, MeterView view);

juce::String textFor(MeterView view);

} // namespace analog::leveler
