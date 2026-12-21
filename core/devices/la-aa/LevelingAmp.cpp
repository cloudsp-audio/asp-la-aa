// spec §2 signal flow, §3 controls, §4 S1 to S5, P1 and P5.
#include "devices/la-aa/LevelingAmp.h"

#include "components/realtime/ScopedDenormalFlush.h"
#include "devices/la-aa/AmplifierValues.h"
#include "devices/la-aa/LevelingAmpValues.h"

#include <algorithm>
#include <cmath>
#include <span>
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

// spec §3 tapers: share of the track below the wiper.
double wiperShare(std::span<const values::TaperPoint> points, double dial) noexcept {
    std::size_t upper = 1;
    while (upper + 1 < points.size() && dial > points[upper].dial)
        ++upper;
    const values::TaperPoint &from = points[upper - 1];
    const values::TaperPoint &to = points[upper];
    return from.wiper + (dial - from.dial) / (to.dial - from.dial) * (to.wiper - from.wiper);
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
    cells_ = {};
    controls_ = readTargets();
    sideChain_.setHfSidechainOhms(controls_.r37Ohms);
    samplesToR37Step_ = 0;
    gainReductionDb_.store(0.0, std::memory_order_relaxed);
}

// spec §3: dial positions to circuit values. COMPRESS shorts R7 (§4 S2, SW3).
LevelingAmp::Controls LevelingAmp::readTargets() const noexcept {
    return {wiperShare(values::peakReductionTaper, targets_[peakReduction].load()),
            wiperShare(amplifier_values::gainTaper, targets_[gain].load()),
            targets_[mode].load() >= 0.5 ? values::r7Ohms : 0.0,
            targets_[sidechainHf].load() / parameterInfo[sidechainHf].maximum *
                values::r37MaximumOhms};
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
    const bool resting = isResting(io, channels, samples);
    const int cellsInUse = config_.stereoLink ? 1 : channels;
    if (resting)
        for (int channel = 0; channel < channels; ++channel)
            std::fill_n(io[channel], samples, 0.0f);
    for (int i = 0; i < samples; ++i) {
        advanceControls(targets);
        if (resting)
            for (int cell = 0; cell < cellsInUse; ++cell)
                cell_.processSample(cells_[static_cast<std::size_t>(cell)], 0.0);
        else if (linkedPair)
            processLinkedPair(io, i);
        else if (config_.stereoLink)
            processSample(cells_[0], io, 0, channels, i);
        else
            for (int channel = 0; channel < channels; ++channel)
                processSample(cells_[static_cast<std::size_t>(channel)], io, channel, channel + 1,
                              i);
    }
    updateGainReduction(channels);
}

// Silence into circuits without any charge gives silence and leaves them as they are. Only the
// cells go on, because the panel glows a little at 0 V. -0 and
// denormal input is silence too.
bool LevelingAmp::isResting(const float *const *io, int channels, int samples) const noexcept {
    for (int channel = 0; channel < channels; ++channel) {
        if (io[channel] == nullptr ||
            !(channels_[static_cast<std::size_t>(channel)] == ChannelState{}) ||
            !std::all_of(io[channel], io[channel] + samples,
                         [](float value) { return value == 0.0f; }))
            return false;
    }
    return channels > 0;
}

// spec §4 S2: node C against the same divider with a dark cell.
void LevelingAmp::updateGainReduction(int channels) noexcept {
    const double dividerSiemens = 1.0 / (tapOhms_ + controls_.r7Ohms) + 1.0 / values::r1Ohms;
    const double darkSiemens = dividerSiemens + cell_.siemens({});
    double deepestDb = 0.0;
    const int cells = config_.stereoLink ? std::min(channels, 1) : channels;
    for (int i = 0; i < cells; ++i) {
        const double cellSiemens = cell_.siemens(cells_[static_cast<std::size_t>(i)]);
        const double ratio = (dividerSiemens + cellSiemens) / darkSiemens;
        deepestDb = std::max(deepestDb, 20.0 * std::log10(ratio));
    }
    gainReductionDb_.store(deepestDb, std::memory_order_relaxed);
}

// One sample of the channels that share a cell. spec §4 P5: the larger panel voltage drives it, so
// the louder side sets the reduction. Choosing behind the side-chains keeps their filters free of
// jumps when the louder side changes.
// The cell's conductance from the previous sample closes the loop. Light only adds conductance and
// the dark cell loses it over milliseconds, so one sample of delay cannot make the gain oscillate.
// A hard onset can overshoot by one sample of light.
void LevelingAmp::processSample(OptoCell::State &cell, float *const *io, int firstChannel,
                                int endChannel, int sample) noexcept {
    const InputAttenuator::CellFeed feed =
        attenuator_.feedFor(cell_.siemens(cell), controls_.r7Ohms);
    const double swingVolts = OptoCell::driverSwingVolts(cell);
    std::array<double, maxChannels> cellVolts{};
    double loudestPanelVolts = 0.0;
    bool anyChannel = false;
    for (int channel = firstChannel; channel < endChannel; ++channel) {
        if (io[channel] == nullptr)
            continue;
        const auto index = static_cast<std::size_t>(channel);
        const AttenuatorVolts volts = attenuator_.processSample(
            channels_[index].attenuator, lineVoltsOf(io[channel][sample]), feed);
        cellVolts[index] = volts.cell;
        loudestPanelVolts = std::max(loudestPanelVolts,
                                     std::abs(panelVolts(channels_[index], volts.tap, swingVolts)));
        anyChannel = true;
    }
    if (!anyChannel)
        return;
    cell_.processSample(cell, loudestPanelVolts);

    for (int channel = firstChannel; channel < endChannel; ++channel) {
        if (io[channel] == nullptr)
            continue;
        const auto index = static_cast<std::size_t>(channel);
        // GAIN is behind the side-chain's tap, so it cannot change the compression.
        writeOutput(cell, io, channel, sample,
                    amplifier_.processSample(channels_[index].amplifier,
                                             controls_.gainWiper * cellVolts[index]));
    }
}

// processSample() for two linked channels in lockstep, bit for bit the same.
void LevelingAmp::processLinkedPair(float *const *io, int sample) noexcept {
    OptoCell::State &cell = cells_[0];
    const InputAttenuator::CellFeed feed =
        attenuator_.feedFor(cell_.siemens(cell), controls_.r7Ohms);
    const double swingVolts = OptoCell::driverSwingVolts(cell);
    const AttenuatorPairVolts volts = attenuator_.processPair(
        channels_[0].attenuator, channels_[1].attenuator,
        analog::math::pairOf(lineVoltsOf(io[0][sample]), lineVoltsOf(io[1][sample])), feed);
    const analog::math::DoublePair panel =
        abs(sideChain_.processPair(channels_[0].drive, channels_[1].drive,
                                   analog::math::splat(controls_.peakReductionWiper) * volts.tap,
                                   values::r3Share, swingVolts));
    cell_.processSample(cell, std::max(leftOf(panel), rightOf(panel)));

    const analog::math::DoublePair wiperVolts =
        analog::math::splat(controls_.gainWiper) * volts.cell;
    const std::array<double, 2> outputVolts = amplifier_.processPair(
        channels_[0].amplifier, channels_[1].amplifier, leftOf(wiperVolts), rightOf(wiperVolts));
    for (int channel = 0; channel < 2; ++channel)
        writeOutput(cell, io, channel, sample, outputVolts[static_cast<std::size_t>(channel)]);
}

double LevelingAmp::lineVoltsOf(float input) const noexcept {
    return std::isfinite(input) ? static_cast<double>(input) * config_.fullScaleVolts : 0.0;
}

// spec §4 P1: the PEAK REDUCTION wiper to the light panel.
double LevelingAmp::panelVolts(ChannelState &channel, double tapVolts,
                               double swingVolts) const noexcept {
    return sideChain_.processSample(channel.drive, controls_.peakReductionWiper * tapVolts,
                                    values::r3Share, swingVolts);
}

void LevelingAmp::writeOutput(OptoCell::State &cell, float *const *io, int channel, int sample,
                              double outputVolts) noexcept {
    if (std::isfinite(outputVolts)) {
        io[channel][sample] = static_cast<float>(outputVolts * perFullScaleVolt_);
        return;
    }
    channels_[static_cast<std::size_t>(channel)] = {};
    cell = {};
    if (config_.stereoLink)
        for (ChannelState &linked : channels_)
            linked.drive = {};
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
