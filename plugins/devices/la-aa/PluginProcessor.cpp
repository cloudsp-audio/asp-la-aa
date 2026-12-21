#include "PluginProcessor.h"

#include "AnimationState.h"
#include "FactoryPresetHistory.h"
#include "FactoryPresets.h"
#include "GpuAccelerationState.h"
#include "LevelerEditor.h"
#include "ParameterLayout.h"
#include "StartupDefaults.h"
#include "TrimLinkProperty.h"
#include "UiScaleProperty.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {

using namespace analog::la_aa;
using namespace analog::la_aa::shell;
namespace oversampling = analog::oversampling;

constexpr int maxDeviceChannels = 2;
constexpr double bypassFadeSeconds = 0.01;
constexpr double levelAverageSeconds = 0.02;
// The model was voiced at 2x Zero latency; that stays the starting point when nothing is stored.
constexpr auto defaultRealtimeFactor = analog::shared::OversamplingFactor::x2;

// Run inside a second OversampledDevice, it gives the dry signal the wet path's exact
// resampling delay (the Zero Latency filters delay highs more than lows).
class PassThroughDevice final : public analog::DeviceProcessor {
  public:
    void prepare(double, int, int) override {}
    void reset() noexcept override {}
    void process(float *const *, int, int) noexcept override {}
    bool setParameter(std::string_view, double) noexcept override { return false; }
    int getLatencySamples() const noexcept override { return 0; }
    int getTailSamples() const noexcept override { return 0; }
    std::uint64_t getStageResetCount() const noexcept override { return 0; }
};

constexpr const char *productSlug = "la-aa";
const juce::StringArray globalParameterIds{bypassId};
// Global options: live in the settings file only, never in the saved state, presets or A/B.
const char *const globalStateKeys[] = {uiScalePercentKey,
                                       analog::settings::gpuAccelerationKey,
                                       analog::settings::animationsKey,
                                       oversampling::realtimeFactorKey,
                                       oversampling::offlineFactorKey,
                                       oversampling::phaseKey,
                                       oversampling::offlinePhaseKey};

constexpr int stateVersion = 1;
constexpr const char *stateVersionKey = "x_state_version";
constexpr const char *pluginSlugKey = "x_plugin";
constexpr const char *pluginVersionKey = "x_plugin_version";

constexpr float trimMirrorToleranceDb = 0.01f;
constexpr int activePollMs = 100;
constexpr int idlePollMs = 500;
constexpr int idlePollStepMs = 100;

std::array<std::string_view, parameterCount> deviceParameterIds() {
    std::array<std::string_view, parameterCount> ids;
    for (std::size_t i = 0; i < parameterCount; ++i)
        ids[i] = parameterInfo[i].id;
    return ids;
}

analog::presets::PresetConfig createPresetConfig() {
    analog::presets::PresetConfig config;
    config.pluginId = productSlug;
    config.pluginName = JucePlugin_Name;
    config.userFolder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                            .getChildFile(analog::settings::companyName)
                            .getChildFile(config.pluginName)
                            .getChildFile("Presets");
    config.excludedParameterIds = globalParameterIds;
    config.excludedStateKeys = {uiScalePercentKey,
                                analog::settings::gpuAccelerationKey,
                                analog::settings::animationsKey,
                                oversampling::realtimeFactorKey,
                                oversampling::offlineFactorKey,
                                oversampling::phaseKey,
                                oversampling::offlinePhaseKey,
                                analog::abcompare::AbCompare::activeSlotKey,
                                analog::abcompare::AbCompare::comparisonKey};
    config.stateDefaults = {{trimLinkKey, defaultTrimLink}};
    config.embedded = &factoryPresetFiles;
    config.factoryHistory.assign(std::begin(analog::presets::factoryPresetHistory), std::end(analog::presets::factoryPresetHistory));
    return config;
}

analog::settings::StartupDefaults builtInGlobalSettings() {
    analog::settings::StartupDefaults defaults;
    defaults.realtimeFactor = defaultRealtimeFactor;
    defaults.offlineFactor = oversampling::defaultOfflineFactor;
    defaults.phase = oversampling::defaultPhase;
    defaults.offlinePhase = oversampling::defaultOfflinePhase;
    defaults.uiScalePercent = defaultUiScalePercent;
    defaults.gpuAcceleration = analog::settings::defaultGpuAcceleration;
    defaults.animations = analog::settings::defaultAnimations;
    return defaults;
}

analog::settings::StartupDefaults loadGlobalSettings() {
    auto &settings = analog::settings::UserSettings::shared();
    if (settings.file().existsAsFile())
        return analog::settings::StartupDefaults::load(settings);
    const auto defaults = builtInGlobalSettings();
    defaults.save(settings);
    return defaults;
}

void applyGlobalSettings(juce::ValueTree &state) {
    const auto stored = loadGlobalSettings();
    state.setProperty(
        oversampling::realtimeFactorKey,
        analog::shared::factorValue(stored.realtimeFactor.value_or(defaultRealtimeFactor)),
        nullptr);
    state.setProperty(oversampling::offlineFactorKey,
                      analog::shared::factorValue(
                          stored.offlineFactor.value_or(oversampling::defaultOfflineFactor)),
                      nullptr);
    state.setProperty(oversampling::phaseKey,
                      oversampling::tokenOf(stored.phase.value_or(oversampling::defaultPhase)),
                      nullptr);
    state.setProperty(
        oversampling::offlinePhaseKey,
        oversampling::tokenOf(stored.offlinePhase.value_or(oversampling::defaultOfflinePhase)),
        nullptr);
    state.setProperty(uiScalePercentKey, stored.uiScalePercent.value_or(defaultUiScalePercent),
                      nullptr);
    state.setProperty(analog::settings::gpuAccelerationKey,
                      stored.gpuAcceleration.value_or(analog::settings::defaultGpuAcceleration),
                      nullptr);
    state.setProperty(analog::settings::animationsKey,
                      stored.animations.value_or(analog::settings::defaultAnimations), nullptr);
}

analog::abcompare::AbCompareConfig createAbCompareConfig() {
    analog::abcompare::AbCompareConfig config;
    config.excludedParameterIds = globalParameterIds;
    using analog::presets::PresetManager;
    config.slotStateKeys = {{trimLinkKey, defaultTrimLink},
                            {PresetManager::presetNameKey, juce::String()},
                            {PresetManager::presetPathKey, juce::String()},
                            {PresetManager::presetFactoryKey, false},
                            {PresetManager::presetValuesKey, juce::String()}};
    config.presetNameKey = PresetManager::presetNameKey;
    return config;
}

} // namespace

LevelerProcessor::LevelerProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters_(*this, nullptr, "state", createParameterLayout()),
      presets_(parameters_, createPresetConfig()), abCompare_(parameters_, createAbCompareConfig()),
      realtimeFactor_(defaultRealtimeFactor),
      device_(
          [this] {
              auto amp = std::make_unique<LevelingAmp>();
              amps_.push_back(amp.get());
              return amp;
          },
          deviceParameterIds()),
      dryAligner_([] { return std::make_unique<PassThroughDevice>(); },
                  std::span<const std::string_view>{}) {
    for (std::size_t i = 0; i < parameterCount; ++i)
        rawValues_[i] = parameters_.getRawParameterValue(
            juce::String(parameterInfo[i].id.data(), parameterInfo[i].id.size()));
    bypassRaw_ = parameters_.getRawParameterValue(bypassId);
    inTrimRaw_ = parameters_.getRawParameterValue(inTrimId);
    outTrimRaw_ = parameters_.getRawParameterValue(outTrimId);
    mixRaw_ = parameters_.getRawParameterValue(mixId);
    parameters_.addParameterListener(inTrimId, this);
    parameters_.addParameterListener(outTrimId, this);
    applyGlobalSettings(parameters_.state);
    parameters_.state.addListener(this);
    refreshTrimLinkFlag();
    readOversamplingState();
    presets_.rescan();
    loadDefaultPreset();
    startTimer(activePollMs);
}

LevelerProcessor::~LevelerProcessor() {
    stopTimer();
    parameters_.state.removeListener(this);
    parameters_.removeParameterListener(inTrimId, this);
    parameters_.removeParameterListener(outTrimId, this);
}

// A fresh instance starts on the root-level "Default.aspreset" only (matched by relative path, so a
// Default in a subfolder is never used); a host-restored state replaces it later.
void LevelerProcessor::loadDefaultPreset() {
    for (int i = 0; i < presets_.flatCount(); ++i)
        if (const auto *node = presets_.nodeAtFlatIndex(i);
            node != nullptr && !node->isFolder && node->relativePath == "Default.aspreset") {
            presets_.load(*node);
            return;
        }
}

juce::AudioProcessorParameter *LevelerProcessor::getBypassParameter() const {
    return parameters_.getParameter(bypassId);
}

bool LevelerProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const {
    const auto &output = layouts.getMainOutputChannelSet();
    return (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo()) &&
           output == layouts.getMainInputChannelSet();
}

void LevelerProcessor::saveStartupDefaults() {
    analog::settings::StartupDefaults defaults;
    defaults.realtimeFactor = realtimeFactor_.load();
    defaults.offlineFactor = offlineFactor_.load();
    defaults.phase = realtimePhase_.load();
    defaults.offlinePhase = offlinePhase_.load();
    defaults.uiScalePercent =
        static_cast<int>(parameters_.state.getProperty(uiScalePercentKey, defaultUiScalePercent));
    defaults.gpuAcceleration = static_cast<bool>(parameters_.state.getProperty(
        analog::settings::gpuAccelerationKey, analog::settings::defaultGpuAcceleration));
    defaults.animations = static_cast<bool>(parameters_.state.getProperty(
        analog::settings::animationsKey, analog::settings::defaultAnimations));
    defaults.save(analog::settings::UserSettings::shared());
}

analog::shared::OversamplingPhase LevelerProcessor::activePhase(bool nonRealtime) const noexcept {
    return nonRealtime ? offlinePhase_.load() : realtimePhase_.load();
}

void LevelerProcessor::readOversamplingState() {
    const auto &state = parameters_.state;
    realtimeFactor_ = oversampling::factorFromNumber(state[oversampling::realtimeFactorKey])
                          .value_or(defaultRealtimeFactor);
    offlineFactor_ = oversampling::factorFromNumber(state[oversampling::offlineFactorKey])
                         .value_or(oversampling::defaultOfflineFactor);
    realtimePhase_ = oversampling::phaseFromToken(state[oversampling::phaseKey].toString())
                         .value_or(oversampling::defaultPhase);
    offlinePhase_ = oversampling::phaseFromToken(state[oversampling::offlinePhaseKey].toString())
                        .value_or(oversampling::defaultOfflinePhase);
    if (prepared_.load() && juce::MessageManager::existsAndIsCurrentThread()) {
        setLatencySamples(activeLatency());
        return;
    }
    latencyDirty_ = true;
    wakeTimer();
}

// Below 44.1 kHz the device refuses to prepare and the audio passes unchanged, with no latency.
int LevelerProcessor::activeLatency() const noexcept {
    if (!deviceReady_)
        return 0;
    const bool nonRealtime = isNonRealtime();
    return device_.latencyFor(analog::shared::OversamplingController::wantedSetting(
        nonRealtime, realtimeFactor_.load(), offlineFactor_.load(), activePhase(nonRealtime)));
}

void LevelerProcessor::parameterChanged(const juce::String &id, float) {
    // May run on the audio thread: atomic stores only there (wakeTimer checks the thread).
    if (id == inTrimId)
        inTrimTouched_ = true;
    else if (id == outTrimId)
        outTrimTouched_ = true;
    wakeTimer();
}

void LevelerProcessor::valueTreePropertyChanged(juce::ValueTree &tree,
                                                const juce::Identifier &property) {
    if (tree != parameters_.state)
        return;
    if (property == juce::Identifier(trimLinkKey)) {
        refreshTrimLinkFlag();
        wakeTimer();
    } else if (property == juce::Identifier(oversampling::realtimeFactorKey) ||
               property == juce::Identifier(oversampling::offlineFactorKey) ||
               property == juce::Identifier(oversampling::phaseKey) ||
               property == juce::Identifier(oversampling::offlinePhaseKey)) {
        readOversamplingState();
    }
}

void LevelerProcessor::wakeTimer() {
    if (juce::MessageManager::existsAndIsCurrentThread() && getTimerInterval() != activePollMs)
        startTimer(activePollMs);
}

void LevelerProcessor::refreshTrimLinkFlag() {
    const bool linked =
        static_cast<bool>(parameters_.state.getProperty(trimLinkKey, defaultTrimLink));
    if (linked && !trimLinked_.exchange(true))
        inTrimTouched_ = true; // output follows input when link is switched on
    else if (!linked)
        trimLinked_ = false;
}

bool LevelerProcessor::mirrorLinkedTrims() {
    const bool inTouched = inTrimTouched_.exchange(false);
    const bool outTouched = outTrimTouched_.exchange(false);
    if (!trimLinked_.load() || (!inTouched && !outTouched))
        return inTouched || outTouched;
    const float inDb = inTrimRaw_->load();
    const float outDb = outTrimRaw_->load();
    if (std::abs(inDb + outDb) <= trimMirrorToleranceDb)
        return true;
    const bool followInput = inTouched || !outTouched;
    auto *target = parameters_.getParameter(followInput ? outTrimId : inTrimId);
    if (target != nullptr)
        target->setValueNotifyingHost(target->convertTo0to1(followInput ? -inDb : -outDb));
    return true;
}

bool LevelerProcessor::reportPendingLatency() {
    if (!prepared_.load() || !latencyDirty_.exchange(false))
        return false;
    setLatencySamples(activeLatency());
    return true;
}

void LevelerProcessor::timerCallback() {
    const bool trimsWorked = mirrorLinkedTrims();
    const bool latencyWorked = reportPendingLatency();
    const int interval = getTimerInterval();
    if (trimsWorked || latencyWorked) {
        if (interval != activePollMs)
            startTimer(activePollMs);
    } else if (interval < idlePollMs) {
        startTimer(std::min(idlePollMs, interval + idlePollStepMs));
    }
}

void LevelerProcessor::setNonRealtime(bool isNonRealtime) noexcept {
    const bool changed = isNonRealtime != this->isNonRealtime();
    AudioProcessor::setNonRealtime(isNonRealtime);
    if (!changed || !prepared_.load())
        return;
    if (juce::MessageManager::existsAndIsCurrentThread())
        setLatencySamples(activeLatency());
    else
        latencyDirty_ = true;
}

void LevelerProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    maxBlockSize_ = std::max(samplesPerBlock, 1);
    prepared_ = false;
    pushParametersToDevice();
    try {
        device_.prepare(sampleRate, maxBlockSize_, maxDeviceChannels);
        deviceReady_ = true;
    } catch (const std::runtime_error &) {
        // Sample rate outside the device's range (below 44.1 kHz): the audio passes unchanged.
        deviceReady_ = false;
    }
    if (deviceReady_) {
        const bool nonRealtime = isNonRealtime();
        controller_.prepare(sampleRate, nonRealtime, realtimeFactor_.load(), offlineFactor_.load(),
                            activePhase(nonRealtime), device_);
        controller_.setSettingChangeKind(analog::shared::SwitchKind::FadeOutIn);
        controller_.setModeFlipKind(analog::shared::SwitchKind::FadeOutIn);
    }
    constexpr int dryFadeSamples = 64;
    int largestLatency = 0;
    if (deviceReady_)
        for (const auto mode : analog::shared::allOversamplingPhases)
            largestLatency = std::max(
                largestLatency, device_.latencyFor({analog::shared::maxOversamplingFactor, mode}));
    dryPad_.prepare(largestLatency, maxBlockSize_, maxDeviceChannels, dryFadeSamples);
    dryPad_.setDelay(deviceReady_ ? device_.getLatencySamples() : 0);
    dryPad_.reset();
    tailSeconds_ = deviceReady_ ? device_.getTailSamples() / sampleRate : 0.0;
    setLatencySamples(activeLatency());
    latencyDirty_ = false;
    prepared_ = true;
    outputLevel_ = 0.0f;

    dryBuffer_.setSize(maxDeviceChannels, maxBlockSize_);
    alignedDry_.setSize(maxDeviceChannels, maxBlockSize_);
    dryAligner_.prepare(sampleRate, maxBlockSize_, maxDeviceChannels);
    dryAlignerRunning_ = false;
    inTrim_.prepare(sampleRate, maxBlockSize_);
    outTrim_.prepare(sampleRate, maxBlockSize_);
    mix_.prepare(sampleRate, maxBlockSize_, maxDeviceChannels);
    pushExtrasToCore();
    inTrim_.reset();
    outTrim_.reset();
    mix_.reset();
    wetGain_.reset(sampleRate, bypassFadeSeconds);
    wetGain_.setCurrentAndTargetValue(bypassRaw_->load() >= 0.5f ? 0.0f : 1.0f);
}

void LevelerProcessor::pushParametersToDevice() noexcept {
    for (std::size_t i = 0; i < parameterCount; ++i)
        device_.setParameter(parameterInfo[i].id, rawValues_[i]->load());
}

void LevelerProcessor::pushExtrasToCore() noexcept {
    inTrim_.setGainDb(inTrimRaw_->load());
    outTrim_.setGainDb(trimLinked_.load() ? -inTrimRaw_->load() : outTrimRaw_->load());
    mix_.setMix(mixRaw_->load() * 0.01f);
}

void LevelerProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    const juce::ScopedNoDenormals noDenormals;
    audioBlocks_.fetch_add(1, std::memory_order_relaxed);
    const int totalSamples = buffer.getNumSamples();
    if (!deviceReady_) {
        measureOutput(buffer);
        return;
    }
    // One read, so the factor and the phase always come from the same mode.
    const bool nonRealtime = isNonRealtime();
    controller_.beginBlock(nonRealtime, realtimeFactor_.load(), offlineFactor_.load(),
                           activePhase(nonRealtime), totalSamples, device_);
    // Same kind as both controller kinds set in prepareToPlay, so the paths switch in step.
    dryAligner_.setTarget(device_.targetSetting(), device_.latencyFor(device_.targetSetting()),
                          analog::shared::SwitchKind::FadeOutIn);
    pushParametersToDevice();
    pushExtrasToCore();
    wetGain_.setTargetValue(bypassRaw_->load() >= 0.5f ? 0.0f : 1.0f);
    dryPad_.setDelay(device_.getLatencySamples());
    const int channels = std::min(buffer.getNumChannels(), maxDeviceChannels);
    // The host may exceed the block size it announced; the core accepts at most that size.
    for (int start = 0; start < totalSamples; start += maxBlockSize_)
        processChunk(buffer, start, std::min(maxBlockSize_, totalSamples - start), channels);
    measureOutput(buffer);
}

// A channel with NaN or infinity counts as silent, so the needle falls instead of sticking.
void LevelerProcessor::measureOutput(const juce::AudioBuffer<float> &buffer) noexcept {
    const int samples = buffer.getNumSamples();
    if (samples == 0)
        return;
    float loudestSum = 0.0f;
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel) {
        float sum = 0.0f;
        for (const float *sample = buffer.getReadPointer(channel), *end = sample + samples;
             sample != end; ++sample)
            sum += std::abs(*sample);
        loudestSum = std::isfinite(sum) ? std::max(loudestSum, sum) : loudestSum;
    }
    const float level =
        loudestSum / static_cast<float>(samples) * juce::MathConstants<float>::halfPi;
    const auto step =
        static_cast<float>(1.0 - std::exp(-samples / (levelAverageSeconds * getSampleRate())));
    const float previous = outputLevel_.load(std::memory_order_relaxed);
    outputLevel_.store(previous + step * (level - previous), std::memory_order_relaxed);
}

// Only the instance in use reports a reduction; the others never run.
double LevelerProcessor::gainReductionDb() const noexcept {
    double deepestDb = 0.0;
    for (const LevelingAmp *amp : amps_)
        deepestDb = std::max(deepestDb, amp->getGainReductionDb());
    return deepestDb;
}

// The device keeps running while bypassed, so its slow cell state still follows the programme and
// the gain is right the moment bypass is released.
void LevelerProcessor::processChunk(juce::AudioBuffer<float> &buffer, int start, int count,
                                    int channels) noexcept {
    float *io[maxDeviceChannels] = {};
    for (int channel = 0; channel < channels; ++channel) {
        io[channel] = buffer.getWritePointer(channel) + start;
        dryBuffer_.copyFrom(channel, 0, io[channel], count);
    }
    float *dry[maxDeviceChannels] = {};
    for (int channel = 0; channel < channels; ++channel)
        dry[channel] = dryBuffer_.getWritePointer(channel);
    const bool alignDry = !mix_.fullyWet();
    float *mixDry[maxDeviceChannels] = {};
    for (int channel = 0; channel < channels; ++channel) {
        mixDry[channel] = alignDry ? alignedDry_.getWritePointer(channel) : dry[channel];
        if (alignDry)
            alignedDry_.copyFrom(channel, 0, io[channel], count);
    }
    dryPad_.process(dry, channels, count);
    if (alignDry) {
        // Idle while fully wet; a clean restart is masked by the mix ramp from 1.
        if (!dryAlignerRunning_)
            dryAligner_.reset();
        dryAligner_.process(mixDry, channels, count);
    }
    dryAlignerRunning_ = alignDry;
    inTrim_.process(io, channels, count);
    device_.process(io, channels, count);
    outTrim_.process(io, channels, count);
    mix_.process(mixDry, io, channels, count);
    if (!wetGain_.isSmoothing()) {
        if (wetGain_.getTargetValue() < 0.5f)
            for (int channel = 0; channel < channels; ++channel)
                std::copy_n(dry[channel], count, io[channel]);
        return;
    }
    for (int sample = 0; sample < count; ++sample) {
        const float wet = wetGain_.getNextValue();
        for (int channel = 0; channel < channels; ++channel)
            io[channel][sample] = dry[channel][sample] * (1.0f - wet) + io[channel][sample] * wet;
    }
}

juce::AudioProcessorEditor *LevelerProcessor::createEditor() {
    // JUCE destroys the editor before the processor, so capturing `this` is safe.
    const auto provider = [this] {
        const auto status = oversamplingStatus().read();
        OversamplingDiagnosticsView view;
        view.realtimeLatencySamples =
            deviceReady_ ? device_.exactLatencyFor({realtimeFactor_.load(), realtimePhase_.load()}) : -1.0;
        view.offlinePassRunning = status.offlinePassRunning;
        view.lastOfflinePassSeconds = status.lastOfflinePassSeconds;
        view.lastOfflinePassFactor = static_cast<int>(status.lastOfflinePassFactor);
        view.hasOfflinePass = status.offlinePassCount > 0;
        return view;
    };
    auto *editor = new analog::leveler::LevelerEditor(
        *this, parameters_,
        {[this] { return gainReductionDb(); }, [this] { return outputLevel(); },
         [this] { return audioBlocks(); }},
        provider, &presets_, &abCompare_, &editorResources_);
    editor->onSaveStartupDefaults = [this] { saveStartupDefaults(); };
    return editor;
}

int LevelerProcessor::getNumPrograms() { return std::max(1, presets_.embeddedCount()); }

int LevelerProcessor::getCurrentProgram() { return currentProgram_; }

void LevelerProcessor::setCurrentProgram(int index) {
    if (!juce::MessageManager::existsAndIsCurrentThread())
        return;
    if (presets_.loadEmbedded(index))
        currentProgram_ = index;
}

const juce::String LevelerProcessor::getProgramName(int index) {
    return presets_.embeddedCount() > 0 ? presets_.embeddedName(index) : juce::String("Default");
}

void LevelerProcessor::getStateInformation(juce::MemoryBlock &destination) {
    if (juce::MessageManager::existsAndIsCurrentThread())
        abCompare_.comparisonActive();
    auto state = parameters_.copyState();
    for (const auto *key : globalStateKeys)
        state.removeProperty(key, nullptr);
    state.setProperty(stateVersionKey, stateVersion, nullptr);
    state.setProperty(pluginSlugKey, productSlug, nullptr);
    state.setProperty(pluginVersionKey, JucePlugin_VersionString, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destination);
}

void LevelerProcessor::setStateInformation(const void *data, int sizeInBytes) {
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(parameters_.state.getType()) ||
        xml->getStringAttribute(pluginSlugKey) != productSlug)
        return;
    if (xml->getIntAttribute(stateVersionKey, stateVersion) > stateVersion)
        return;
    auto restored = juce::ValueTree::fromXml(*xml);
    for (const auto *key : {stateVersionKey, pluginSlugKey, pluginVersionKey})
        restored.removeProperty(key, nullptr);
    // Version 1 states may carry no trims or mix: initialize first so missing ones read neutral.
    applyGlobalSettings(restored);
    presets_.initialize();
    parameters_.replaceState(restored);
    if (!parameters_.state.hasProperty(trimLinkKey))
        parameters_.state.setProperty(trimLinkKey, defaultTrimLink, nullptr);
    refreshTrimLinkFlag();
    readOversamplingState();
    presets_.stateWasReplaced();
    abCompare_.stateWasReplaced();
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new LevelerProcessor(); }
