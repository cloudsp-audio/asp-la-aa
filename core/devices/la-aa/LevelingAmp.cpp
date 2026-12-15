// spec §2 signal flow, §3 controls, §4 S1 to S5, P1 and P5.
#include "devices/la-aa/LevelingAmp.h"

#include "components/realtime/ScopedDenormalFlush.h"
#include "devices/la-aa/AmplifierValues.h"
#include "devices/la-aa/LevelingAmpValues.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace analog::la_aa {

namespace {

constexpr double smoothingSeconds = 0.010;
// A new R37 needs a matrix inversion, so it moves once per this many samples.
constexpr int r37Interval = 16;
constexpr double settledR37Ohms = 1.0;

bool isValidConfig(const LevelingAmpConfig &config) noexcept {
    return config.generatorOhms >= 0.0 && config.generatorOhms <= 100000.0 &&
           std::isfinite(config.fullScaleVolts) && config.fullScaleVolts > 0.0 &&
           config.r22Ohms >= amplifier_values::r22MinimumOhms &&
           config.r22Ohms <= amplifier_values::r22MaximumOhms &&
           config.loadOhms >= amplifier_values::loadMinimumOhms &&
           config.loadOhms <= amplifier_values::loadMaximumOhms &&
           config.c4Farads >= amplifier_values::c4MinimumFarads &&
           config.c4Farads <= amplifier_values::c4MaximumFarads;
}

// Node B seen from R7 at mid-band, spec §4 S1 and S2: generator and T1, R5, R6, R2.
double midBandTapOhms(double generatorOhms) noexcept {
    const auto parallel = [](double a, double b) { return a * b / (a + b); };
    const double sourceOhms = (generatorOhms + values::inputPrimaryOhms) * values::inputTurnsRatio *
                              values::inputTurnsRatio;
    return parallel(parallel(sourceOhms, values::r5Ohms) + values::r6Ohms, values::r2Ohms);
}

// spec §3 PEAK REDUCTION: share of the track below the wiper.
double peakReductionFraction(double dial) noexcept {
    const auto &points = values::peakReductionTaper;
    std::size_t upper = 1;
    while (upper + 1 < points.size() && dial > points[upper].dial)
        ++upper;
    const values::TaperPoint &from = points[upper - 1];
    const values::TaperPoint &to = points[upper];
    return from.wiper + (dial - from.dial) / (to.dial - from.dial) * (to.wiper - from.wiper);
}

// spec §3 GAIN: share of the track below the wiper.
double gainFraction(double dial) noexcept {
    constexpr double base = amplifier_values::gainTaperBase;
    return (std::pow(base, dial / 100.0) - 1.0) / (base - 1.0);
}

} // namespace

LevelingAmp::LevelingAmp(const LevelingAmpConfig &config) : config_(config) {
    if (!isValidConfig(config))
        throw std::invalid_argument("LevelingAmp: config value out of range");
    for (std::size_t i = 0; i < parameterCount; ++i)
        targets_[i].store(parameterInfo[i].defaultValue);
}

void LevelingAmp::prepare(double sampleRate, int maxBlockSize, int numChannels) {
    if (!amplifier_.prepare(config_.r22Ohms, sampleRate, config_.loadOhms, config_.c4Farads))
        throw std::runtime_error("LevelingAmp: the amplifier could not be prepared");
    maxBlockSize_ = std::max(maxBlockSize, 0);
    numChannels_ = std::clamp(numChannels, 0, maxChannels);
    sampleRate_ = sampleRate;
    tapOhms_ = midBandTapOhms(config_.generatorOhms);
    perFullScaleVolt_ = 1.0 / config_.fullScaleVolts;
    smoothingStep_ = 1.0 - std::exp(-1.0 / (smoothingSeconds * sampleRate));
    r37SmoothingStep_ = 1.0 - std::exp(-r37Interval / (smoothingSeconds * sampleRate));
    attenuator_.prepare(config_.generatorOhms, sampleRate);
    sideChain_.prepare(sampleRate);
    cell_.prepare(sampleRate);
    reset();
}

// stageResetCount_ counts over the instance's life and is not cleared.
void LevelingAmp::reset() noexcept {
    channels_ = {};
    sideChains_ = {};
    controls_ = readTargets();
    sideChain_.setHfSidechainOhms(controls_.r37Ohms);
    samplesToR37Step_ = 0;
    gainReductionDb_.store(0.0, std::memory_order_relaxed);
}

// spec §3: dial positions to circuit values. COMPRESS shorts R7 (§4 S2, SW3).
LevelingAmp::Controls LevelingAmp::readTargets() const noexcept {
    return {
        peakReductionFraction(targets_[peakReduction].load()), gainFraction(targets_[gain].load()),
        targets_[mode].load() >= 0.5 ? values::r7Ohms : 0.0,
        targets_[sidechainHf].load() / parameterInfo[sidechainHf].maximum * values::r37MaximumOhms};
}

void LevelingAmp::advanceControls(const Controls &targets) noexcept {
    const auto glide = [this](double &value, double target) {
        value += smoothingStep_ * (target - value);
    };
    glide(controls_.peakReductionWiper, targets.peakReductionWiper);
    glide(controls_.gainWiper, targets.gainWiper);
    glide(controls_.r7Ohms, targets.r7Ohms);

    if (samplesToR37Step_ == 0) {
        samplesToR37Step_ = r37Interval;
        const double distance = targets.r37Ohms - controls_.r37Ohms;
        if (distance != 0.0) {
            controls_.r37Ohms = std::abs(distance) < settledR37Ohms
                                    ? targets.r37Ohms
                                    : controls_.r37Ohms + r37SmoothingStep_ * distance;
            sideChain_.setHfSidechainOhms(controls_.r37Ohms);
        }
    }
    --samplesToR37Step_;
}

void LevelingAmp::process(float *const *io, int numChannels, int numSamples) noexcept {
    const analog::realtime::ScopedDenormalFlush denormalGuard;

    if (io == nullptr)
        return;
    const int channels = std::min(numChannels, numChannels_);
    const int samples = std::min(numSamples, maxBlockSize_);
    const Controls targets = readTargets();
    const bool linkedPair =
        config_.stereoLink && channels == 2 && io[0] != nullptr && io[1] != nullptr;
    for (int i = 0; i < samples; ++i) {
        advanceControls(targets);
        if (linkedPair)
            processLinkedPair(io, i);
        else if (config_.stereoLink)
            processSample(sideChains_[0], io, 0, channels, i);
        else
            for (int channel = 0; channel < channels; ++channel)
                processSample(sideChains_[static_cast<std::size_t>(channel)], io, channel,
                              channel + 1, i);
    }
    updateGainReduction(channels);
}

// spec §4 S2: node C against the same divider with a dark cell.
void LevelingAmp::updateGainReduction(int channels) noexcept {
    const double dividerSiemens = 1.0 / (tapOhms_ + controls_.r7Ohms) + 1.0 / values::r1Ohms;
    const double darkSiemens = dividerSiemens + cell_.siemens({});
    double deepestDb = 0.0;
    const int cells = config_.stereoLink ? std::min(channels, 1) : channels;
    for (int i = 0; i < cells; ++i) {
        const OptoCell::State &cell = sideChains_[static_cast<std::size_t>(i)].cell;
        const double ratio = (dividerSiemens + cell_.siemens(cell)) / darkSiemens;
        deepestDb = std::max(deepestDb, 20.0 * std::log10(ratio));
    }
    gainReductionDb_.store(deepestDb, std::memory_order_relaxed);
}

// One sample of the channels that share a side-chain.
// The cell's conductance from the previous sample closes the loop. Light only adds conductance and
// the dark cell loses it over milliseconds, so one sample of delay cannot make the gain oscillate.
// A hard onset can overshoot by one sample of light.
void LevelingAmp::processSample(SideChainState &sideChain, float *const *io, int firstChannel,
                                int endChannel, int sample) noexcept {
    const InputAttenuator::CellFeed feed =
        attenuator_.feedFor(cell_.siemens(sideChain.cell), controls_.r7Ohms);
    std::array<double, maxChannels> cellVolts{};
    double wiperVoltsSum = 0.0;
    int activeChannels = 0;
    for (int channel = firstChannel; channel < endChannel; ++channel) {
        if (io[channel] == nullptr)
            continue;
        const auto index = static_cast<std::size_t>(channel);
        const AttenuatorVolts volts = attenuator_.processSample(
            channels_[index].attenuator, lineVoltsOf(io[channel][sample]), feed);
        cellVolts[index] = volts.cell;
        wiperVoltsSum += controls_.peakReductionWiper * volts.tap;
        ++activeChannels;
    }
    if (activeChannels == 0)
        return;
    driveCell(sideChain, wiperVoltsSum / activeChannels);

    for (int channel = firstChannel; channel < endChannel; ++channel) {
        if (io[channel] == nullptr)
            continue;
        const auto index = static_cast<std::size_t>(channel);
        // GAIN is behind the side-chain's tap, so it cannot change the compression.
        writeOutput(sideChain, io, channel, sample,
                    amplifier_.processSample(channels_[index].amplifier,
                                             controls_.gainWiper * cellVolts[index]));
    }
}

// processSample() for two linked channels in lockstep, bit for bit the same.
void LevelingAmp::processLinkedPair(float *const *io, int sample) noexcept {
    SideChainState &sideChain = sideChains_[0];
    const InputAttenuator::CellFeed feed =
        attenuator_.feedFor(cell_.siemens(sideChain.cell), controls_.r7Ohms);
    const std::array<AttenuatorVolts, 2> volts =
        attenuator_.processPair(channels_[0].attenuator, channels_[1].attenuator,
                                lineVoltsOf(io[0][sample]), lineVoltsOf(io[1][sample]), feed);
    double wiperVoltsSum = 0.0;
    for (const AttenuatorVolts &channel : volts)
        wiperVoltsSum += controls_.peakReductionWiper * channel.tap;
    driveCell(sideChain, wiperVoltsSum / 2);

    const std::array<double, 2> outputVolts = amplifier_.processPair(
        channels_[0].amplifier, channels_[1].amplifier, controls_.gainWiper * volts[0].cell,
        controls_.gainWiper * volts[1].cell);
    for (int channel = 0; channel < 2; ++channel)
        writeOutput(sideChain, io, channel, sample, outputVolts[static_cast<std::size_t>(channel)]);
}

double LevelingAmp::lineVoltsOf(float input) const noexcept {
    return std::isfinite(input) ? static_cast<double>(input) * config_.fullScaleVolts : 0.0;
}

// spec §4 P5: the link ties node S of two equal units, which leaves the mean of their node S
// voltages there. V3 is linear up to node S, so one V3 fed with the mean gives the same.
void LevelingAmp::driveCell(SideChainState &sideChain, double meanWiperVolts) noexcept {
    const double panelVolts =
        sideChain_.processSample(sideChain.drive, meanWiperVolts, values::r3Share);
    cell_.processSample(sideChain.cell, panelVolts);
}

void LevelingAmp::writeOutput(SideChainState &sideChain, float *const *io, int channel, int sample,
                              double outputVolts) noexcept {
    if (std::isfinite(outputVolts)) {
        io[channel][sample] = static_cast<float>(outputVolts * perFullScaleVolt_);
        return;
    }
    channels_[static_cast<std::size_t>(channel)] = {};
    sideChain = {};
    ++stageResetCount_;
    io[channel][sample] = 0.0f;
}

bool LevelingAmp::setParameter(std::string_view id, double value) noexcept {
    for (std::size_t i = 0; i < parameterCount; ++i) {
        if (parameterInfo[i].id != id)
            continue;
        if (!std::isfinite(value))
            return false;
        targets_[i].store(std::clamp(value, parameterInfo[i].minimum, parameterInfo[i].maximum));
        return true;
    }
    return false;
}

int LevelingAmp::getLatencySamples() const noexcept { return 0; }

// At normal levels: C5 with T2, or C1, is the slowest part of the audio path. The offset that C2
// keeps after grid current is left out: it starts at least 60 dB down and settles within seconds.
// 0 before prepare().
int LevelingAmp::getTailSamples() const noexcept {
    return static_cast<int>(std::ceil(amplifier_.normalTailSeconds() * sampleRate_));
}

int LevelingAmp::getSettleSamples() const noexcept {
    const double seconds = std::max(OptoCell::settleSeconds(), amplifier_.tailSeconds());
    return static_cast<int>(std::ceil(seconds * sampleRate_));
}

double LevelingAmp::getGainReductionDb() const noexcept {
    return gainReductionDb_.load(std::memory_order_relaxed);
}

std::uint64_t LevelingAmp::getStageResetCount() const noexcept { return stageResetCount_; }

} // namespace analog::la_aa
