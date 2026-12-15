#pragma once

#include <juce_core/juce_core.h>

#include <utility>
#include <vector>

namespace analog::la_aa::shell {

// Relative path (e.g. "Bass/Warm.aspreset") and file bytes of every embedded preset, in the fixed
// program-list order. Built once per process and never changed.
const std::vector<std::pair<juce::String, juce::MemoryBlock>> &factoryPresetFiles();

} // namespace analog::la_aa::shell
