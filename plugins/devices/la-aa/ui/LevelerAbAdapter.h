#pragma once

#include "abcompare/AbCompare.h"
#include "ui/topbar/AbSwitch.h"

namespace analog::leveler {

// Lets the shared top bar drive the processor's A/B backend.
class LevelerAbAdapter final : public topbar::AbSwitch {
  public:
    explicit LevelerAbAdapter(abcompare::AbCompare &backend) : backend_(backend) {}

    int activeSlot() const override { return backend_.activeSlot(); }
    void select(int slot) override { backend_.select(slot); }
    void copyAToB() override { backend_.copyAToB(); }
    void addListener(juce::ChangeListener *listener) override {
        backend_.addChangeListener(listener);
    }
    void removeListener(juce::ChangeListener *listener) override {
        backend_.removeChangeListener(listener);
    }

  private:
    abcompare::AbCompare &backend_;
};

} // namespace analog::leveler
