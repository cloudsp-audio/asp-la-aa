#include "LevelerEditor.h"

#include "LevelerArtData.h"
#include "ParameterLayout.h"
#include "settings/AnimationState.h"
#include "settings/GpuAccelerationState.h"
#include "settings/TrimLinkProperty.h"
#include "settings/UiScaleProperty.h"
#include "ui/topbar/ControlMotion.h"
#include "ui/topbar/InputLog.h"

#include <cstdlib>
#include <utility>

namespace analog::leveler {

namespace {

constexpr int barHeight = topbar::metrics::barHeight;
constexpr int designWidth = LevelerFaceplate::width;
constexpr int designHeight = barHeight + LevelerFaceplate::height;

constexpr int meterHz = 30;
// The top bar polls at the same ~4 Hz as on the other devices.
constexpr int ticksPerBarRefresh = meterHz / 4;

// Main fill of artwork/flat-minimal/svg/backplate.svg.
const juce::Colour backplateColour(211, 208, 201);

int sanitisedPercent(const juce::var &stored) {
    if (!(stored.isInt() || stored.isInt64() || stored.isDouble()))
        return defaultUiScalePercent;
    const int percent = static_cast<int>(stored);
    int nearest = defaultUiScalePercent;
    for (const int choice : {75, 85, 100, 150, 200})
        if (std::abs(choice - percent) < std::abs(nearest - percent))
            nearest = choice;
    return nearest;
}

const juce::AudioProcessorParameter *hostParameterOf(juce::Component &component) {
    const auto *control = dynamic_cast<PanelControl *>(&component);
    return control != nullptr ? control->hostParameter() : nullptr;
}

} // namespace

LevelerEditor::LevelerEditor(juce::AudioProcessor &processor,
                             juce::AudioProcessorValueTreeState &state, MeterSource meterSource,
                             OversamplingDiagnosticsProvider diagnostics,
                             presets::PresetManager *presets, abcompare::AbCompare *abCompare,
                             std::unique_ptr<LevelerEditorResources> *resourceHolder)
    : AudioProcessorEditor(processor), state_(state), diagnostics_(std::move(diagnostics)),
      presets_(presets),
      uiScalePercent_(
          sanitisedPercent(state.state.getProperty(uiScalePercentKey, defaultUiScalePercent))),
      gpuAcceleration_(static_cast<bool>(state.state.getProperty(
          settings::gpuAccelerationKey, settings::defaultGpuAcceleration))),
      resources_(resourceHolder != nullptr ? resourceHolder : &ownedResources_),
      meterSource_(std::move(meterSource)),
      hostMenu_(*this, state, analog::la_aa::shell::bypassId, hostParameterOf) {
    if (abCompare != nullptr)
        abAdapter_ = std::make_unique<LevelerAbAdapter>(*abCompare);
    setResizable(false, false);
    applyAnimations(storedAnimations());

    content_.setSize(designWidth, designHeight);
    addAndMakeVisible(content_);
    applyUiScale();

    const juce::Component::SafePointer<LevelerEditor> self(this);
    placeholder_ = std::make_unique<LoadingPlaceholder>([self] {
        juce::MessageManager::callAsync([self] {
            if (self != nullptr)
                self->buildContent();
        });
    });
    addAndMakeVisible(*placeholder_);
    placeholder_->setBounds(getLocalBounds());
    // The CLAP wrapper leaves wrapperType undefined.
    const auto wrapper = processor.wrapperType;
    if (wrapper == juce::AudioProcessor::wrapperType_VST3 ||
        wrapper == juce::AudioProcessor::wrapperType_Undefined)
        earlyCover_ = std::make_unique<EarlyLoadingCover>(
            *this, LevelerArtData::loading_placeholder_bmp,
            static_cast<std::size_t>(LevelerArtData::loading_placeholder_bmpSize),
            wrapper == juce::AudioProcessor::wrapperType_VST3);
    topbar::inputlog::attachGlobalMouseLog();
}

LevelerEditor::~LevelerEditor() { stopTimer(); }

void LevelerEditor::buildContent() {
    if (faceplate_ != nullptr)
        return;
    if (*resources_ == nullptr)
        *resources_ = std::make_unique<LevelerEditorResources>();
    faceplate_ = std::make_unique<LevelerFaceplate>(state_, meterSource_,
                                                    topbar::Theme::forBackplate(backplateColour));
    faceplate_->setTopLeftPosition(0, barHeight);
    content_.addAndMakeVisible(*faceplate_);
    topBar_ = std::make_unique<topbar::TopBar>(makeBarConfig());
    topBar_->setTopLeftPosition(0, 0);
    content_.addAndMakeVisible(*topBar_);
}

void LevelerEditor::finishLoading() {
    buildContent();
    earlyCover_.reset();
    placeholder_.reset();
}

void LevelerEditor::resized() {
    if (placeholder_ != nullptr)
        placeholder_->setBounds(getLocalBounds());
}

// The first paint with the real UI in place lets the cover fade away.
void LevelerEditor::paintOverChildren(juce::Graphics &) {
    if (faceplate_ == nullptr || placeholder_ == nullptr)
        return;
    const juce::Component::SafePointer<LevelerEditor> self(this);
    juce::MessageManager::callAsync([self] {
        if (self == nullptr || self->placeholder_ == nullptr)
            return;
        self->earlyCover_.reset();
        self->placeholder_->fadeOut([self] { self->placeholder_.reset(); });
    });
}

topbar::TopBarConfig LevelerEditor::makeBarConfig() {
    if (!diagnostics_)
        diagnostics_ = [] { return OversamplingDiagnosticsView{}; };
    topbar::TopBarConfig config{state_};
    config.processor = getAudioProcessor();
    config.presets = presets_;
    config.abSwitch = abAdapter_.get();
    config.diagnostics = diagnostics_;
    config.uiScalePercent = [this] { return uiScalePercent_; };
    config.setUiScalePercent = [this](int percent) { setUiScalePercent(percent); };
    config.gpuAccelerationAvailable = [this] { return renderingEngineChoiceAvailable(); };
    config.gpuAcceleration = [this] { return gpuAcceleration_; };
    config.setGpuAcceleration = [this](bool on) { setGpuAcceleration(on); };
    config.animations = [this] { return animations_; };
    config.setAnimations = [this](bool on) { setAnimations(on); };
    config.onSaveStartupDefaults = [this] {
        if (onSaveStartupDefaults)
            onSaveStartupDefaults();
    };
    config.theme = topbar::Theme::forBackplate(backplateColour);
    config.manualFileName = "ASP LA-AA Manual.pdf";
    config.onlineManualUrl = "https://github.com/cloudsp-audio/asp-la-aa/blob/main/plugins/"
                             "devices/la-aa/manual/manual.md";
    config.repositoryUrl = "https://github.com/cloudsp-audio/asp-la-aa";
    config.trimLinkKey = trimLinkKey;
    config.trimLinkDefault = defaultTrimLink;
    return config;
}

// Seen only in the part-pixel along the edges at sizes that are not whole pixels.
void LevelerEditor::paint(juce::Graphics &graphics) { graphics.fillAll(backplateColour); }

void LevelerEditor::setUiScalePercent(int percent) {
    percent = sanitisedPercent(percent);
    if (percent == uiScalePercent_)
        return;
    uiScalePercent_ = percent;
    state_.state.setProperty(uiScalePercentKey, percent, nullptr);
    applyUiScale();
}

void LevelerEditor::setGpuAcceleration(bool enabled) {
    if (enabled == gpuAcceleration_)
        return;
    gpuAcceleration_ = enabled;
    state_.state.setProperty(settings::gpuAccelerationKey, enabled, nullptr);
    applyRenderingEngine();
}

void LevelerEditor::setAnimations(bool on) {
    if (on == animations_)
        return;
    state_.state.setProperty(settings::animationsKey, on, nullptr);
    applyAnimations(on);
}

bool LevelerEditor::storedAnimations() const {
    return static_cast<bool>(
        state_.state.getProperty(settings::animationsKey, settings::defaultAnimations));
}

// Marks this editor, so it covers every faceplate and top-bar control inside it.
void LevelerEditor::applyAnimations(bool on) {
    animations_ = on;
    topbar::ControlMotion::setAnimationsEnabled(*this, on);
}

bool LevelerEditor::renderingEngineChoiceAvailable() const {
    auto *peer = getPeer();
    return peer != nullptr && peer->getAvailableRenderingEngines().size() > 1;
}

// The engine active when a peer is first seen is the platform default.
void LevelerEditor::applyRenderingEngine() {
    auto *peer = getPeer();
    if (peer == nullptr) {
        enginePeer_ = nullptr;
        return;
    }
    const auto engines = peer->getAvailableRenderingEngines();
    if (engines.size() < 2)
        return;
    if (peer != enginePeer_) {
        enginePeer_ = peer;
        if (defaultEngineIndex_ < 0)
            defaultEngineIndex_ = peer->getCurrentRenderingEngine();
    }
    int target = defaultEngineIndex_;
    if (!gpuAcceleration_)
        for (int i = 0; i < engines.size(); ++i)
            if (engines[i].containsIgnoreCase("Software"))
                target = i;
    if (peer->getCurrentRenderingEngine() != target)
        peer->setCurrentRenderingEngine(target);
}

void LevelerEditor::parentHierarchyChanged() {
    if (earlyCover_ != nullptr && getPeer() != nullptr)
        earlyCover_->editorWindowCreated();
    updateTimer();
    applyRenderingEngine();
}

// JUCE's VST3 attached() asks this after the host has set its frame and before it creates the
// editor's window. FL Studio keeps its frame at a default size until the editor reports its size,
// so the size is reported here first.
bool LevelerEditor::wantsLayerBackedView() const {
    if (processor.wrapperType == juce::AudioProcessor::wrapperType_VST3 && getPeer() == nullptr)
        const_cast<LevelerEditor *>(this)->askHostToFitEditor();
    return juce::AudioProcessorEditor::wantsLayerBackedView();
}

// The VST3 wrapper reports the editor's size to the host whenever the editor's bounds change.
void LevelerEditor::askHostToFitEditor() {
    setTopLeftPosition(0, 1);
    setTopLeftPosition(0, 0);
}

void LevelerEditor::updateTimer() {
    if (isShowing())
        startTimerHz(meterHz);
    else
        stopTimer();
}

// Polled, because the host can swap the whole state tree, which sends no notification.
void LevelerEditor::timerCallback() {
    if (faceplate_ == nullptr)
        return;
    faceplate_->refresh();
    static_assert(ticksPerBarRefresh > 0);
    if (++barTicks_ < ticksPerBarRefresh)
        return;
    barTicks_ = 0;
    topBar_->refresh();
    const bool storedGpu = static_cast<bool>(
        state_.state.getProperty(settings::gpuAccelerationKey, settings::defaultGpuAcceleration));
    const bool gpuChanged = storedGpu != gpuAcceleration_;
    gpuAcceleration_ = storedGpu;
    if (gpuChanged || getPeer() != enginePeer_)
        applyRenderingEngine();
    if (const bool storedOn = storedAnimations(); storedOn != animations_)
        applyAnimations(storedOn);
    const int stored =
        sanitisedPercent(state_.state.getProperty(uiScalePercentKey, defaultUiScalePercent));
    if (stored == uiScalePercent_)
        return;
    uiScalePercent_ = stored;
    applyUiScale();
}

void LevelerEditor::applyUiScale() {
    const float factor = static_cast<float>(uiScalePercent_) / 100.0f;
    content_.setTransform(juce::AffineTransform::scale(factor));
    setSize(juce::roundToInt(designWidth * factor), juce::roundToInt(designHeight * factor));
}

} // namespace analog::leveler
