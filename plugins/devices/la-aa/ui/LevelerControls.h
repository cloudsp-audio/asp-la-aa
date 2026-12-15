#pragma once

#include "LevelerArt.h"
#include "MeterView.h"
#include "ParameterLink.h"
#include "ui/topbar/ControlMotion.h"
#include "ui/topbar/KnobGesture.h"

#include <functional>
#include <optional>

namespace analog::leveler {

// Base of every moving part of the panel: an 80x80 canvas centred on the part, with a smaller area
// that takes the mouse. It asks for the value tag while the pointer is over it or drags it.
class PanelControl : public juce::Component {
  public:
    // Empty text hides the tag.
    using ReadoutCallback = std::function<void(const PanelControl &, const juce::String &text)>;

    PanelControl(const LevelerArt &art, juce::Point<int> centre, juce::Point<int> hitSize,
                 ReadoutCallback readout);

    // For the host's own right-click menu; null for a control that is no host parameter.
    virtual juce::RangedAudioParameter *hostParameter() const { return nullptr; }

    // Shows the current value if the pointer is over the control or drags it.
    void refreshReadout();

    bool hitTest(int x, int y) override;
    void mouseEnter(const juce::MouseEvent &) override { showReadout(); }
    void mouseExit(const juce::MouseEvent &) override { hideReadoutUnlessInUse(); }

  protected:
    virtual juce::String readoutText() const = 0;
    void showReadout() { readout_(*this, readoutText()); }
    void hideReadoutUnlessInUse();
    void drawPart(juce::Graphics &graphics, LevelerArt::Part part, float degrees) const;

    bool pressed_ = false;

  private:
    const LevelerArt &art_;
    juce::Point<int> hitSize_;
    ReadoutCallback readout_;
};

// Continuous control, by default with a 300 degree turn. Dragging up turns clockwise; Ctrl/Cmd is fine, Shift
// snaps to tenths of the range, an Alt-click returns to the default, a double-click asks for
// typing.
class DialKnob final : public PanelControl {
  public:
    using TypeInCallback = std::function<void(DialKnob &)>;

    struct Look {
        LevelerArt::Part turning;
        float startDegrees; // how far it is turned from its drawing at the minimum value
        std::optional<LevelerArt::Part> still = {}; // drawn under it
        float turnDegrees = 300.0f; // clockwise from the minimum to the maximum
    };

    DialKnob(const LevelerArt &art, juce::Point<int> centre, int hitDiameter,
             ReadoutCallback readout, TypeInCallback typeIn, juce::RangedAudioParameter &parameter,
             Look look);
    ~DialKnob() override;

    juce::RangedAudioParameter *hostParameter() const override { return &link_.parameter(); }

    void paint(juce::Graphics &graphics) override;
    void mouseDown(const juce::MouseEvent &event) override;
    void mouseDrag(const juce::MouseEvent &event) override;
    void mouseUp(const juce::MouseEvent &event) override;
    void modifierKeysChanged(const juce::ModifierKeys &modifiers) override;
    void mouseWheelMove(const juce::MouseEvent &event,
                        const juce::MouseWheelDetails &wheel) override;

  private:
    juce::String readoutText() const override;
    float range() const { return link_.maximum() - link_.minimum(); }
    void valueChanged();

    TypeInCallback typeIn_;
    Look look_;
    topbar::ControlMotion motion_;
    ParameterLink link_;
    // Both empty unless the knob is held; dragging_ once the host gesture has begun.
    std::optional<topbar::KnobGesture> gesture_;
    bool dragging_ = false;
    bool wheeling_ = false;
};

// Two-position lever. A click flips it, a vertical drag moves it to that side.
class ToggleSwitch final : public PanelControl {
  public:
    struct Positions {
        float upValue; // the parameter's value with the lever up, 0 or 1
        juce::String upText, downText;
    };

    ToggleSwitch(const LevelerArt &art, juce::Point<int> centre, ReadoutCallback readout,
                 juce::RangedAudioParameter &parameter, Positions positions);
    ~ToggleSwitch() override;

    juce::RangedAudioParameter *hostParameter() const override { return &link_.parameter(); }

    void paint(juce::Graphics &graphics) override;
    void mouseDown(const juce::MouseEvent &event) override;
    void mouseDrag(const juce::MouseEvent &event) override;
    void mouseUp(const juce::MouseEvent &event) override;

  private:
    juce::String readoutText() const override;
    bool isUp() const { return (link_.value() >= 0.5f) == (positions_.upValue >= 0.5f); }
    void setUp(bool up);

    Positions positions_;
    ParameterLink link_;
    bool dragged_ = false;
};

// Three-position selector for the meter. Dragging up or the wheel turns it one stop at a time, an
// Alt-click returns to gain reduction.
class MeterSelector final : public PanelControl {
  public:
    MeterSelector(const LevelerArt &art, juce::Point<int> centre, ReadoutCallback readout,
                  juce::AudioProcessorValueTreeState &state);

    MeterView view() const { return view_; }
    // Picks up a view restored with the plugin state.
    void refresh() { show(readMeterView(state_)); }

    void paint(juce::Graphics &graphics) override;
    void mouseDown(const juce::MouseEvent &event) override;
    void mouseDrag(const juce::MouseEvent &event) override;
    void mouseUp(const juce::MouseEvent &event) override;
    void mouseWheelMove(const juce::MouseEvent &event,
                        const juce::MouseWheelDetails &wheel) override;

  private:
    juce::String readoutText() const override { return textFor(view_); }
    void show(MeterView view);
    void choose(int position);

    juce::AudioProcessorValueTreeState &state_;
    MeterView view_;
    topbar::ControlMotion motion_;
    int positionAtPress_ = 0;
};

} // namespace analog::leveler
