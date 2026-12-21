#pragma once

#include "components/DeviceProcessor.h"
#include "devices/la-aa/AmplifierValues.h"
#include "devices/la-aa/InputAttenuator.h"
#include "devices/la-aa/LevelingAmpParameters.h"
#include "devices/la-aa/OptoCell.h"
#include "devices/la-aa/OutputAmplifier.h"
#include "devices/la-aa/SideChainDrive.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <string_view>

namespace analog::la_aa {

// Code-level settings, fixed per instance. Not plugin parameters.
struct LevelingAmpConfig {
    // [0, 100000]. FITTED with the load below to the bass loss of two real units [DATA-1, DATA-2];
    // what drove them is not known.
    double generatorOhms = 285.0;
    // > 0; a sample value of 1.0, in and out. A full-scale sine is +16 dBu, ASSUMED: the most that
    // the interface behind the second recorded unit [DATA-2] gives.
    double fullScaleVolts = 6.91;
    double loadOhms = amplifier_values::loadOhms; // [600, 100000], behind the output
    double r22Ohms = amplifier_values::r22Ohms;   // [20000, 100000], sets the amplifier's feedback
    double c4Farads = amplifier_values::c4Farads; // [50e-12, 380e-12], a trimmer for the treble
    bool stereoLink = true;                       // one cell for both channels, spec §4 P5
};

// Optical leveling amplifier, spec §2: S1 and S2 (InputAttenuator), the side-chain P1
// (SideChainDrive), the cell that closes the loop (OptoCell), then GAIN and S3 to S5
// (OutputAmplifier). Every channel has its own side-chain. Linked channels share one cell, driven
// by the louder side, so their reduction is always equal; without the link each has its own cell.
class LevelingAmp final : public analog::DeviceProcessor {
  public:
    // Throws std::invalid_argument if the config is out of range.
    explicit LevelingAmp(const LevelingAmpConfig &config = {});

    // sampleRate 44100..12288000, maxBlockSize >= 1, numChannels 1..2. Throws std::runtime_error if
    // the amplifier cannot be prepared, as with a sampleRate outside the range.
    void prepare(double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() noexcept override;
    // numSamples 0..maxBlockSize; numChannels <= the prepared count.
    void process(float *const *io, int numChannels, int numSamples) noexcept override;
    // IDs and units: LevelingAmpParameters.h. Values are clamped. Safe from any thread.
    bool setParameter(std::string_view id, double value) noexcept override;

    [[nodiscard]] int getLatencySamples() const noexcept override;
    [[nodiscard]] int getTailSamples() const noexcept override;
    // 120 dB decay of the slowest part, the cell's memory.
    [[nodiscard]] int getSettleSamples() const noexcept override;
    [[nodiscard]] std::uint64_t getStageResetCount() const noexcept override;
    // For a meter: 0 or more, the deeper channel at the end of the last block. Comes from the cell
    // alone, so it needs no signal and ignores GAIN. Safe from any thread.
    [[nodiscard]] double getGainReductionDb() const noexcept;

  private:
    static constexpr int maxChannels = 2;

    struct ChannelState {
        InputAttenuator::State attenuator;
        SideChainDrive::State drive;
        OutputAmplifier::State amplifier;
        bool operator==(const ChannelState &) const = default;
    };

    struct Controls {
        double peakReductionWiper = 0.0;
        double gainWiper = 0.0;
        double r7Ohms = 0.0;
        double r37Ohms = 0.0;
    };

    [[nodiscard]] Controls readTargets() const noexcept;
    void advanceControls(const Controls &targets) noexcept;
    [[nodiscard]] bool isResting(const float *const *io, int channels, int samples) const noexcept;
    void updateGainReduction(int channels) noexcept;
    void processSample(OptoCell::State &cell, float *const *io, int firstChannel, int endChannel,
                       int sample) noexcept;
    void processLinkedPair(float *const *io, int sample) noexcept;
    [[nodiscard]] double lineVoltsOf(float input) const noexcept;
    [[nodiscard]] double panelVolts(ChannelState &channel, double tapVolts,
                                    double swingVolts) const noexcept;
    // A non-finite output resets the channel, its cell and every side-chain that drives it.
    void writeOutput(OptoCell::State &cell, float *const *io, int channel, int sample,
                     double outputVolts) noexcept;

    LevelingAmpConfig config_;
    InputAttenuator attenuator_;
    SideChainDrive sideChain_;
    OptoCell cell_;
    OutputAmplifier amplifier_;
    std::array<ChannelState, maxChannels> channels_{};
    std::array<OptoCell::State, maxChannels> cells_{}; // linked: only the first is in use
    std::array<std::atomic<double>, parameterCount> targets_;
    std::atomic<double> gainReductionDb_{0.0};
    Controls controls_;
    double smoothingStep_ = 1.0;
    double r37SmoothingStep_ = 1.0;
    int samplesToR37Step_ = 0; // runs on across blocks, so the block size never matters
    double sampleRate_ = 48000.0;
    double tapOhms_ = 0.0;
    double perFullScaleVolt_ = 1.0;
    int maxBlockSize_ = 0;
    int numChannels_ = 0;
    std::uint64_t stageResetCount_ = 0;
};

} // namespace analog::la_aa
