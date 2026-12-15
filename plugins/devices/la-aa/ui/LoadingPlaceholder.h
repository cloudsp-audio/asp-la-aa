#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

// A pre-blurred snapshot of the default UI, stretched over the whole editor
// while the real UI is built; fades away on request and then tells its owner.
class LoadingPlaceholder : public juce::Component, private juce::Timer {
public:
  static constexpr int fadeMilliseconds = 150;

  explicit LoadingPlaceholder(std::function<void()> onFirstPaint);

  void fadeOut(std::function<void()> onFinished);
  void paint(juce::Graphics &g) override;

private:
  void timerCallback() override;

  juce::Image image;
  std::function<void()> firstPaintCallback;
  std::function<void()> finishedCallback;
  double fadeStartMs = 0.0;
  bool fading = false;
};
