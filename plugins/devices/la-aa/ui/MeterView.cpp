#include "MeterView.h"

namespace analog::leveler {

namespace {

constexpr const char *meterViewKey = "meter_view";

} // namespace

MeterView readMeterView(const juce::AudioProcessorValueTreeState &state) {
    const int stored = state.state.getProperty(meterViewKey, static_cast<int>(defaultMeterView));
    return static_cast<MeterView>(juce::jlimit(0, meterViewCount - 1, stored));
}

void storeMeterView(juce::AudioProcessorValueTreeState &state, MeterView view) {
    state.state.setProperty(meterViewKey, static_cast<int>(view), nullptr);
    state.processor.updateHostDisplay(
        juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
}

juce::String textFor(MeterView view) {
    switch (view) {
    case MeterView::OutputPlus10:
        return "OUTPUT +10";
    case MeterView::OutputPlus4:
        return "OUTPUT +4";
    default:
        return "GAIN REDUCTION";
    }
}

} // namespace analog::leveler
