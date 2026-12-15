#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <map>
#include <memory>

namespace analog::leveler {

// Vector artwork shared by all editors in a process (through juce::SharedResourcePointer). Moving
// parts stay vectors. The static plate (meter face and backplate) is rasterised at the exact device
// size and cached per size, counted by its users. Message thread only.
class LevelerArt {
  public:
    static constexpr int plateWidth = 1000;
    static constexpr int plateHeight = 276;

    enum class Part { Knob, Switch, ScrewNut, ScrewHead, Needle };

    LevelerArt();

    // Draws a part with its canvas centred on `centre`, turned about it (0 is as drawn by the
    // artist, positive is clockwise).
    void drawPart(juce::Graphics &graphics, Part part, juce::Point<float> centre,
                  float degrees) const;

    struct Plate {
        juce::Image image;
        juce::Colour edgeColour;
    };

    // Each acquire must be paired with one release for the same width.
    Plate acquirePlate(int pixelWidth, int pixelHeight);
    void releasePlate(int pixelWidth);

  private:
    struct CachedPlate {
        Plate plate;
        int users = 0;
    };

    std::unique_ptr<juce::Drawable> meterFace_, backplate_;
    std::array<std::unique_ptr<juce::Drawable>, 5> parts_;
    std::map<int, CachedPlate> plates_;
};

// One editor's claim on the cached plate for its current device scale.
class PlateHolder {
  public:
    explicit PlateHolder(LevelerArt &art) : art_(art) {}
    ~PlateHolder();
    PlateHolder(const PlateHolder &) = delete;
    PlateHolder &operator=(const PlateHolder &) = delete;

    // Does nothing when the pixel size is unchanged.
    void useScale(double physicalScale);
    const LevelerArt::Plate &plate() const { return plate_; }

  private:
    LevelerArt &art_;
    LevelerArt::Plate plate_;
    int width_ = 0;
};

} // namespace analog::leveler
