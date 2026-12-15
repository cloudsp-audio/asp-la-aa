#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstddef>
#include <memory>

// Shows the loading picture in a plain GDI child of the host's window the moment
// the editor's native window is created. JUCE then starts Direct2D on the message
// thread (0.6-1.1 s cold) before it can paint anything; this window covers that
// gap, then sits under JUCE's window until the owner destroys it. Windows only:
// elsewhere, and on any failure, it does nothing and the editor behaves as before.
class EarlyLoadingCover {
public:
  // bmp: a 24-bit BMP file. scaleByWindowDpi: true where the wrapper scales the
  // native window by the window's DPI (VST3), false where the editor's bounds are
  // already physical pixels (CLAP).
  EarlyLoadingCover(juce::Component &editor, const void *bmp, std::size_t bmpSize,
                    bool scaleByWindowDpi);
  ~EarlyLoadingCover();

  // Call when the editor has a native window, before it is shown.
  void editorWindowCreated();

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};
