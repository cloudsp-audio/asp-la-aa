#include "FactoryPresets.h"

#include "LaAaPresetData.h"

#include <algorithm>

namespace analog::la_aa::shell {

namespace {

// The host program order. Never reorder or remove entries: hosts store program numbers.
// Append new presets at the end. Files in presets/ missing from this list are still embedded and
// follow the listed ones in alphabetical order.
const char *const programOrder[] = {
    "Default.aspreset",
    "Vocals/Velvet Lead Vocal.aspreset",
    "Vocals/Vocal Peak Catcher.aspreset",
    "Vocals/Pop Vocal Up Front.aspreset",
    "Vocals/Feather Ballad Vocal.aspreset",
    "Vocals/Backing Vocal Stack.aspreset",
    "Vocals/Steady Rap Vocal.aspreset",
    "Vocals/Soft-Ess Vocal.aspreset",
    "Vocals/Thick Vocal Parallel.aspreset",
    "Vocals/Steady Voice-Over.aspreset",
    "Bass/Even Bass DI.aspreset",
    "Bass/Rock Bass Hold.aspreset",
    "Bass/Warm Bass Amp.aspreset",
    "Bass/Upright Bass Pluck.aspreset",
    "Guitar/Even Acoustic Strum.aspreset",
    "Guitar/Light Fingerpicked Gtr.aspreset",
    "Guitar/Electric Rhythm Hold.aspreset",
    "Guitar/Clean Lead Sustain.aspreset",
    "Keys & Strings/Piano Leveller.aspreset",
    "Keys & Strings/Steady Organ.aspreset",
    "Keys & Strings/Silky Strings.aspreset",
    "Keys & Strings/Brass Section Hold.aspreset",
    "Drums/Snare Thwack.aspreset",
    "Drums/Glued Drum Kit.aspreset",
    "Drums/Tamed Overheads.aspreset",
    "Drums/Room Mic Crush.aspreset",
    "Drums/Kit Smash Parallel.aspreset",
    "Bus/Mix Bus Touch.aspreset",
    "Bus/Stem Soft Limit.aspreset",
    "Chains/Smooth Before Fast Comp.aspreset",
    "Chains/Smooth After Fast Comp.aspreset",
    "Creative/Reverb Tail Swell.aspreset",
    "Creative/Tamed Delay Return.aspreset",
    "Creative/Low-End Grit Smash.aspreset",
    "Creative/Tube Colour Only.aspreset",
    "Creative/Guitar Bloom Parallel.aspreset",
    "Bass/Bass Hair.aspreset",
    "Keys & Strings/Splatty Keys.aspreset",
    "Vocals/Breathy Vocal.aspreset",
    "Vocals/Overdriven Vocal.aspreset",
};

juce::MemoryBlock resourceNamed(const juce::String &fileName) {
    for (int i = 0; i < LaAaPresetData::namedResourceListSize; ++i)
        if (fileName == LaAaPresetData::originalFilenames[i]) {
            int size = 0;
            const char *data =
                LaAaPresetData::getNamedResource(LaAaPresetData::namedResourceList[i], size);
            return juce::MemoryBlock(data, static_cast<size_t>(size));
        }
    return {};
}

std::vector<std::pair<juce::String, juce::MemoryBlock>> buildFactoryPresetFiles() {
    std::vector<std::pair<juce::String, juce::MemoryBlock>> files;
    juce::StringArray listed;
    for (const char *path : programOrder) {
        const juce::String relativePath(path);
        auto bytes = resourceNamed(relativePath.fromLastOccurrenceOf("/", false, false));
        if (bytes.getSize() == 0)
            continue;
        listed.add(relativePath.fromLastOccurrenceOf("/", false, false));
        files.emplace_back(relativePath, std::move(bytes));
    }
    juce::StringArray unlisted;
    for (int i = 0; i < LaAaPresetData::namedResourceListSize; ++i)
        if (!listed.contains(LaAaPresetData::originalFilenames[i]))
            unlisted.add(LaAaPresetData::originalFilenames[i]);
    unlisted.sort(true);
    for (const auto &name : unlisted)
        files.emplace_back(name, resourceNamed(name));
    return files;
}

} // namespace

const std::vector<std::pair<juce::String, juce::MemoryBlock>> &factoryPresetFiles() {
    static const auto files = buildFactoryPresetFiles();
    return files;
}

} // namespace analog::la_aa::shell
