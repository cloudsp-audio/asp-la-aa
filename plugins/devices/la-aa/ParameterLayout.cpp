#include "ParameterLayout.h"

#include "devices/la-aa/LevelingAmpParameters.h"
#include "dsp/GainTrim.h"
#include "parameters/ParameterText.h"
#include "parameters/ShortNamedParameter.h"

#include <cmath>
#include <memory>
#include <utility>

namespace analog::la_aa::shell {

namespace {

constexpr int versionHint = 1;

static_assert(parameterInfo[peakReduction].id == peakReductionId);
static_assert(parameterInfo[gain].id == gainId);
static_assert(parameterInfo[mode].id == modeId);
static_assert(parameterInfo[sidechainHf].id == sidechainHfId);

using analog::parameters::ShortNamed;
using analog::parameters::ShortNames;

enum class DialSteps { tenths, whole };

void addDial(juce::AudioProcessorValueTreeState::ParameterLayout &layout, Parameter parameter,
             const char *id, const juce::String &name, ShortNames shortNames,
             DialSteps steps = DialSteps::tenths) {
    const ParameterInfo &info = parameterInfo[parameter];
    const auto minimum = static_cast<float>(info.minimum);
    const auto maximum = static_cast<float>(info.maximum);
    const bool whole = steps == DialSteps::whole;
    // Rounded so a fractional core default cannot sit off the whole-number grid.
    const auto defaultValue = whole ? std::round(static_cast<float>(info.defaultValue))
                                    : static_cast<float>(info.defaultValue);
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterFloat>>(
        std::move(shortNames), juce::ParameterID{id, versionHint}, name,
        juce::NormalisableRange<float>(minimum, maximum, whole ? 1.0f : 0.1f), defaultValue,
        whole ? analog::parameters::wholeDialAttributes(minimum, maximum, defaultValue)
              : analog::parameters::dialAttributes(minimum, maximum, defaultValue)));
}

void addTrim(juce::AudioProcessorValueTreeState::ParameterLayout &layout, const char *id,
             const juce::String &name, ShortNames shortNames) {
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterFloat>>(
        std::move(shortNames), juce::ParameterID{id, versionHint}, name,
        juce::NormalisableRange<float>(analog::shared::GainTrim::kMinGainDb,
                                       analog::shared::GainTrim::kMaxGainDb, 0.1f),
        0.0f,
        analog::parameters::gainDbAttributes(analog::shared::GainTrim::kMinGainDb,
                                             analog::shared::GainTrim::kMaxGainDb, 0.0f)));
}

void addMix(juce::AudioProcessorValueTreeState::ParameterLayout &layout) {
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterFloat>>(
        ShortNames{"Mix", "Mix"}, juce::ParameterID{mixId, versionHint}, "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f,
        analog::parameters::percentAttributes(0.0f, 100.0f, 100.0f)));
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    addDial(layout, peakReduction, peakReductionId, "Peak Reduction", {"Peak Red", "PkRd"},
            DialSteps::whole);
    addDial(layout, gain, gainId, "Gain", {"Gain", "Gain"}, DialSteps::whole);
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterChoice>>(
        ShortNames{"Mode", "Mode"}, juce::ParameterID{modeId, versionHint}, "Mode",
        juce::StringArray{"Compress", "Limit"},
        static_cast<int>(parameterInfo[mode].defaultValue)));
    addDial(layout, sidechainHf, sidechainHfId, "Side-chain High", {"SC High", "SCHi"});
    layout.add(std::make_unique<ShortNamed<juce::AudioParameterBool>>(
        ShortNames{"Bypass", "Byp"}, juce::ParameterID{bypassId, versionHint}, "Bypass", false,
        analog::parameters::switchAttributes("Bypassed", "Active", false)));
    addTrim(layout, inTrimId, "Input Trim", {"In Trim", "InTr"});
    addTrim(layout, outTrimId, "Output Trim", {"Out Trim", "OutT"});
    addMix(layout);
    return layout;
}

} // namespace analog::la_aa::shell
