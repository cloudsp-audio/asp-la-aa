#include "LevelerFaceplate.h"

#include "ParameterLayout.h"
#include "devices/la-aa/LevelingAmp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace analog::leveler {

namespace {

namespace ids = analog::la_aa::shell;

constexpr juce::Point<int> modeCentre{109, 187}, sidechainHfCentre{157, 185}, gainCentre{292, 158},
    peakReductionCentre{708, 158}, powerCentre{849, 187}, selectorCentre{849, 98};

constexpr int knobHitDiameter = 80;
constexpr int sidechainHfHitDiameter = 34;
constexpr float knobStartDegrees = -150.0f;
// At 0 the screw sits exactly as drawn.
constexpr float sidechainHfTurnDegrees = 135.0f;

constexpr int readoutOffset = 36;
constexpr int readoutMinWidth = 72;
constexpr int readoutPadding = 12;

// Longer than the largest usual audio block, 8192 samples at 44.1 kHz.
constexpr double audioGoneMs = 300.0;

// Output views only: 0 VU sits 3.5 dB below the audio calibration, matching a widely used
// software model of this unit (measured by screenshot, 2026-12-15).
constexpr double meterReferenceOffsetDb = 3.5;

double gainFor(double decibels) { return std::pow(10.0, decibels / 20.0); }

template <std::size_t count>
double straightLines(double x, const std::array<std::array<double, 2>, count> &points,
                     double tailSlope) {
    if (x <= points.front()[0])
        return points.front()[1];
    for (std::size_t i = 1; i < count; ++i)
        if (x < points[i][0]) {
            const double along = (x - points[i - 1][0]) / (points[i][0] - points[i - 1][0]);
            return points[i - 1][1] + along * (points[i][1] - points[i - 1][1]);
        }
    return points.back()[1] + tailSlope * (x - points.back()[0]);
}

// Needle deflection read off the reference plugin's film; input is level over 0 VU.
double outputDeflection(double level) {
    constexpr std::array<std::array<double, 2>, 6> points{
        {{0.0, 0.0}, {0.126, 0.1025}, {0.252, 0.221}, {0.5, 0.49}, {1.0, 1.0}, {1.419, 1.333}}};
    return straightLines(level, points, 0.795);
}

// Input is the gain as a factor, 1 at no reduction.
double gainReductionDeflection(double gainReductionDb) {
    constexpr std::array<std::array<double, 2>, 4> points{
        {{0.0, 0.0}, {0.127, 0.1025}, {0.288, 0.288}, {1.0, 1.0}}};
    return straightLines(gainFor(-gainReductionDb), points, 0.0);
}

// What a full-scale sine puts out, with 0 VU at `zeroVuDbu`; 1 is 0 VU.
double fullScaleDeflection(double zeroVuDbu) {
    constexpr double zeroDbuVolts = 0.7746;
    const double sineVolts = analog::la_aa::LevelingAmpConfig{}.fullScaleVolts / std::sqrt(2.0);
    return sineVolts * gainFor(meterReferenceOffsetDb) / (zeroDbuVolts * gainFor(zeroVuDbu));
}

juce::RangedAudioParameter &find(juce::AudioProcessorValueTreeState &state, const char *id) {
    auto *parameter = state.getParameter(id);
    jassert(parameter != nullptr);
    return *parameter;
}

} // namespace

LevelerFaceplate::LevelerFaceplate(juce::AudioProcessorValueTreeState &state,
                                   MeterSource meterSource, const topbar::Theme &theme)
    : theme_(theme), meterSource_(std::move(meterSource)), plate_(*art_), readout_(theme_),
      meter_(*art_), mode_(*art_, modeCentre, readoutCallback(), find(state, ids::modeId),
                           {1.0f, "LIMIT", "COMPRESS"}),
      sidechainHf_(
          *art_, sidechainHfCentre, sidechainHfHitDiameter, readoutCallback(), typeInCallback(),
          find(state, ids::sidechainHfId),
          {LevelerArt::Part::ScrewHead, 0.0f, LevelerArt::Part::ScrewNut, sidechainHfTurnDegrees}),
      gain_(*art_, gainCentre, knobHitDiameter, readoutCallback(), typeInCallback(),
            find(state, ids::gainId), {LevelerArt::Part::Knob, knobStartDegrees}),
      peakReduction_(*art_, peakReductionCentre, knobHitDiameter, readoutCallback(),
                     typeInCallback(), find(state, ids::peakReductionId),
                     {LevelerArt::Part::Knob, knobStartDegrees}),
      power_(*art_, powerCentre, readoutCallback(), find(state, ids::bypassId),
             {0.0f, "ON", "OFF"}),
      selector_(*art_, selectorCentre, readoutCallback(), state),
      bypass_(find(state, ids::bypassId)), lastAudioBlocks_(meterSource_.audioBlocks()),
      lastAudioMs_(juce::Time::getMillisecondCounterHiRes()) {
    setOpaque(true);
    setSize(width, height);
    for (juce::Component *part : std::initializer_list<juce::Component *>{
             &meter_, &mode_, &sidechainHf_, &gain_, &peakReduction_, &power_, &selector_})
        addAndMakeVisible(part);
    addChildComponent(readout_);
    meter_.setLamp(isPowered());
    meter_.jumpTo(meterDeflection(true));
}

void LevelerFaceplate::refresh() {
    selector_.refresh();
    const double now = juce::Time::getMillisecondCounterHiRes();
    const auto audioBlocks = meterSource_.audioBlocks();
    if (audioBlocks != lastAudioBlocks_) {
        lastAudioBlocks_ = audioBlocks;
        lastAudioMs_ = now;
    }
    meter_.setLamp(isPowered());
    meter_.follow(meterDeflection(now - lastAudioMs_ < audioGoneMs));
}

// Gain reduction rests at 0 VU and falls to the left; the output rests at the left stop. When the
// host stops sending audio the last readings stay behind, so the needle goes to rest. Without power
// the meter is dead in every view.
double LevelerFaceplate::meterDeflection(bool audioRuns) const {
    if (!isPowered())
        return 0.0;
    const auto view = selector_.view();
    if (view == MeterView::GainReduction)
        return audioRuns ? gainReductionDeflection(meterSource_.gainReductionDb()) : 1.0;
    const double zeroVuDbu = view == MeterView::OutputPlus10 ? 10.0 : 4.0;
    return audioRuns ? outputDeflection(meterSource_.outputLevel() * fullScaleDeflection(zeroVuDbu))
                     : 0.0;
}

void LevelerFaceplate::paint(juce::Graphics &graphics) {
    const double physicalScale = graphics.getInternalContext().getPhysicalPixelScaleFactor();
    plate_.useScale(physicalScale);
    graphics.fillAll(plate_.plate().edgeColour);
    // One plate pixel per device pixel: no resampling.
    const juce::Graphics::ScopedSaveState state(graphics);
    graphics.addTransform(juce::AffineTransform::scale(static_cast<float>(1.0 / physicalScale)));
    graphics.drawImageAt(plate_.plate().image, 0, 0);
}

PanelControl::ReadoutCallback LevelerFaceplate::readoutCallback() {
    return [this](const PanelControl &anchor, const juce::String &text) {
        if (text.isEmpty())
            readout_.hide();
        else if (typeInBox_ == nullptr)
            readout_.show(readoutBounds(anchor, text), text);
    };
}

DialKnob::TypeInCallback LevelerFaceplate::typeInCallback() {
    return [this](DialKnob &knob) { openTypeIn(knob); };
}

void LevelerFaceplate::openTypeIn(DialKnob &knob) {
    if (typeInBox_ != nullptr)
        return;
    readout_.hide();
    auto &parameter = *knob.hostParameter();
    const auto text = topbar::displayText(parameter);
    // Deleted later: the box is still running when it reports.
    typeInBox_ = std::make_unique<topbar::ValueEntryBox>(
        theme_, text, [self = SafePointer(this), &knob](bool accepted, const juce::String &typed) {
            if (accepted)
                topbar::applyTypedText(*knob.hostParameter(), typed);
            juce::MessageManager::callAsync([self, &knob] {
                if (self == nullptr)
                    return;
                self->typeInBox_.reset();
                knob.refreshReadout();
            });
        });
    typeInBox_->setBounds(readoutBounds(knob, text));
    addAndMakeVisible(*typeInBox_);
    typeInBox_->focusAndSelectAll();
}

juce::Rectangle<int> LevelerFaceplate::readoutBounds(const PanelControl &anchor,
                                                     const juce::String &text) const {
    const float textWidth =
        fonts_->textWidth(topbar::Weight::regular, topbar::metrics::fontSize, text);
    const int tagWidth =
        std::max(readoutMinWidth, static_cast<int>(std::ceil(textWidth)) + readoutPadding);
    const auto centre = anchor.getBounds().getCentre();
    return juce::Rectangle<int>(centre.x - tagWidth / 2, centre.y + readoutOffset, tagWidth,
                                topbar::ValueReadout::height)
        .constrainedWithin({width, height});
}

} // namespace analog::leveler
