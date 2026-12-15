#include "LoadingPlaceholder.h"

#include "LevelerArtData.h"

#include <utility>

LoadingPlaceholder::LoadingPlaceholder(std::function<void()> onFirstPaint)
    : firstPaintCallback(std::move(onFirstPaint)) {
  setInterceptsMouseClicks(false, false);
}

void LoadingPlaceholder::fadeOut(std::function<void()> onFinished) {
  if (fading)
    return;
  fading = true;
  finishedCallback = std::move(onFinished);
  fadeStartMs = juce::Time::getMillisecondCounterHiRes();
  startTimerHz(60);
}

void LoadingPlaceholder::paint(juce::Graphics &g) {
  // Decoded here, not in the constructor: the first native image of a process
  // starts the graphics backend (0.6-1 s cold), which must not delay the editor.
  if (image.isNull())
    image = juce::ImageFileFormat::loadFrom(
        LevelerArtData::loading_placeholder_png,
        static_cast<size_t>(LevelerArtData::loading_placeholder_pngSize));
  g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
  g.drawImage(image, getLocalBounds().toFloat(),
              juce::RectanglePlacement::stretchToFit);
  if (auto callback = std::exchange(firstPaintCallback, nullptr))
    callback();
}

void LoadingPlaceholder::timerCallback() {
  const double elapsed = juce::Time::getMillisecondCounterHiRes() - fadeStartMs;
  if (elapsed < fadeMilliseconds) {
    setAlpha(1.0f - static_cast<float>(elapsed / fadeMilliseconds));
    return;
  }
  stopTimer();
  auto finished = std::move(finishedCallback);
  finished();
}
