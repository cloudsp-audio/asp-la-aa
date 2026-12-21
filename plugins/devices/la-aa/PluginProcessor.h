#pragma once

#include "devices/la-aa/LevelingAmp.h"
#include "dsp/DryWetMix.h"
#include "dsp/GainTrim.h"
#include "dsp/LatencyPad.h"
#include "dsp/oversampling/OversampledDevice.h"
#include "dsp/oversampling/OversamplingController.h"

#include "AbCompare.h"
#include "PresetManager.h"
#include "oversampling/OversamplingState.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace analog::leveler {
struct LevelerEditorResources;
}

// Thin host wrapper: parameters, state, bypass and block chunking. All sound lives in core/.
class LevelerProcessor final : public juce::AudioProcessor,
                               private juce::AudioProcessorValueTreeState::Listener,
                               private juce::ValueTree::Listener,
                               private juce::Timer {
  public:
    LevelerProcessor();
    ~LevelerProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { outputLevel_ = 0.0f; }
    // Also called by the VST3 wrapper from the audio thread: never reports from there.
    void setNonRealtime(bool isNonRealtime) noexcept override;
    void processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) override;
    using AudioProcessor::processBlock;
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    juce::AudioProcessorParameter *getBypassParameter() const override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }

    // For the editor: lock-free oversampling status. The processor outlives its editor.
    const analog::shared::OversamplingStatus &oversamplingStatus() const noexcept {
        return controller_.status();
    }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    // Any thread; 0 before the first prepareToPlay.
    double getTailLengthSeconds() const override { return tailSeconds_.load(); }

    analog::presets::PresetManager &presetManager() noexcept { return presets_; }
    analog::abcompare::AbCompare &abCompare() noexcept { return abCompare_; }

    // Writes the current oversampling factors and phases, UI scale, GPU and animations options
    // to the global settings file shared by all plugins. Message thread only.
    void saveStartupDefaults();

    // Host program menu: the embedded factory presets (message thread).
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}

    void getStateInformation(juce::MemoryBlock &destination) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState &parameters() noexcept { return parameters_; }

    // For the panel's meter; safe while audio runs.
    double gainReductionDb() const noexcept;
    float outputLevel() const noexcept { return outputLevel_.load(std::memory_order_relaxed); }
    // Counts processed blocks, so the meter notices when the host stops sending audio. May wrap.
    std::uint32_t audioBlocks() const noexcept {
        return audioBlocks_.load(std::memory_order_relaxed);
    }

  private:
    void parameterChanged(const juce::String &id, float) override;
    void valueTreePropertyChanged(juce::ValueTree &tree, const juce::Identifier &property) override;
    void refreshTrimLinkFlag();
    void loadDefaultPreset();
    // Copies the oversampling state properties into the audio-thread atomics; an invalid value
    // reads as its built-in default. Message thread only.
    void readOversamplingState();
    // Both return true if they had something to do.
    bool mirrorLinkedTrims();
    bool reportPendingLatency();
    void timerCallback() override;
    // Back to the fast poll; message thread only (no-op elsewhere).
    void wakeTimer();
    void pushParametersToDevice() noexcept;
    void pushExtrasToCore() noexcept;
    analog::shared::OversamplingPhase activePhase(bool nonRealtime) const noexcept;
    int activeLatency() const noexcept;
    void processChunk(juce::AudioBuffer<float> &buffer, int start, int count,
                      int channels) noexcept;
    void measureOutput(const juce::AudioBuffer<float> &buffer) noexcept;

    juce::AudioProcessorValueTreeState parameters_;
    analog::presets::PresetManager presets_;
    analog::abcompare::AbCompare abCompare_;
    std::array<std::atomic<float> *, analog::la_aa::parameterCount> rawValues_{};
    std::atomic<float> *bypassRaw_ = nullptr;
    std::atomic<float> *inTrimRaw_ = nullptr;
    std::atomic<float> *outTrimRaw_ = nullptr;
    std::atomic<float> *mixRaw_ = nullptr;
    std::atomic<analog::shared::OversamplingFactor> realtimeFactor_;
    std::atomic<analog::shared::OversamplingFactor> offlineFactor_{
        analog::oversampling::defaultOfflineFactor};
    std::atomic<analog::shared::OversamplingPhase> realtimePhase_{
        analog::oversampling::defaultPhase};
    std::atomic<analog::shared::OversamplingPhase> offlinePhase_{
        analog::oversampling::defaultOfflinePhase};
    analog::shared::GainTrim inTrim_;
    analog::shared::GainTrim outTrim_;
    analog::shared::DryWetMix mix_;
    std::atomic<bool> latencyDirty_{false};
    std::atomic<bool> trimLinked_{false};
    std::atomic<bool> inTrimTouched_{false};
    std::atomic<bool> outTrimTouched_{false};
    std::atomic<bool> prepared_{false};
    // Owned by device_, whose constructor fills this; so it must come before device_.
    std::vector<const analog::la_aa::LevelingAmp *> amps_;
    analog::shared::OversampledDevice device_;
    // The dry signal for Mix below 100 %, through the same resampling as device_.
    analog::shared::OversampledDevice dryAligner_;
    analog::shared::OversamplingController controller_;
    analog::shared::LatencyPad dryPad_;
    juce::AudioBuffer<float> dryBuffer_;
    juce::AudioBuffer<float> alignedDry_;
    bool dryAlignerRunning_ = false;
    juce::SmoothedValue<float> wetGain_{1.0f};
    std::atomic<double> tailSeconds_{0.0};
    // Average of the rectified output over about 20 ms, louder channel; 1 is a full-scale sine.
    std::atomic<float> outputLevel_{0.0f};
    std::atomic<std::uint32_t> audioBlocks_{0};
    int maxBlockSize_ = 1;
    int currentProgram_ = 0;
    std::atomic<bool> deviceReady_{false};
    // Created at the first editor open; message thread only.
    std::unique_ptr<analog::leveler::LevelerEditorResources> editorResources_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LevelerProcessor)
};
