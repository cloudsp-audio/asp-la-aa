#pragma once

#include "LevelerArt.h"
#include "ui/topbar/ControlMotion.h"

namespace analog::leveler {

// The needle over the meter window, and the dark that falls on both when the lamp is off. The face
// is part of the plate below it. Deflection is linear in level, like a real VU meter: 0 is the left
// end of the scale, 1 is 0 VU, 1.41 is +3 VU.
class VuMeter final : public juce::Component {
  public:
    explicit VuMeter(const LevelerArt &art);

    // Moves the needle toward `deflection` by the time passed since the last call, and repaints
    // only if it visibly moved. `averaged`: the reading already lags, as the output level does.
    void follow(double deflection, bool averaged);
    // Puts the needle there at once.
    void jumpTo(double deflection);

    // Fades if the meter is on screen.
    void setLamp(bool on);

    void paint(juce::Graphics &graphics) override;

  private:
    void advance(double target, double seconds, double frequency);
    float needleDegrees() const;
    void repaintIfMoved();

    const LevelerArt &art_;
    double position_ = 1.0;
    double velocity_ = 0.0; // per second
    double lastFollowMs_ = 0.0;
    float drawnDegrees_ = 0.0f;
    bool lampOn_ = true;
    topbar::ControlMotion darkness_{*this, 0.0}; // 0 lit, 1 lamp off
};

} // namespace analog::leveler
