#include "LevelerArt.h"

#include "LevelerArtData.h"

#include <cmath>
#include <initializer_list>
#include <utility>

namespace analog::leveler {

namespace {

constexpr float plateCanvasWidth = 2000.0f;
constexpr float plateCanvasHeight = 552.0f;
constexpr double scaleEpsilon = 1.0e-4;

struct PartGeometry {
    float canvas;  // side of the part's square drawing, in its own pixels
    float designs; // side of the same square on the panel, in design pixels
};

PartGeometry geometryOf(LevelerArt::Part part) {
    if (part == LevelerArt::Part::Needle)
        return {780.0f, 195.0f};
    return {320.0f, 80.0f};
}

void useBestImageFiltering(juce::Drawable &drawable) {
    if (auto *image = dynamic_cast<juce::DrawableImage *>(&drawable))
        image->setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    if (auto *composite = dynamic_cast<juce::DrawableComposite *>(&drawable))
        for (int i = 0; i < composite->getNumChildren(); ++i)
            useBestImageFiltering(composite->getChild(i));
}

std::unique_ptr<juce::Drawable> parse(const char *data, int size) {
    auto drawable = juce::Drawable::createFromImageData(data, static_cast<std::size_t>(size));
    jassert(drawable != nullptr);
    useBestImageFiltering(*drawable);
    return drawable;
}

// The screw is one drawing, but only its head and slot turn.
std::unique_ptr<juce::Drawable> parseScrewWithout(std::initializer_list<const char *> groups) {
    const auto svg = juce::parseXML(juce::String::fromUTF8(
        LevelerArtData::screw_sidechain_svg, LevelerArtData::screw_sidechain_svgSize));
    auto *screw = svg->getChildByAttribute("id", "screwSidechain");
    for (const char *group : groups)
        screw->removeChildElement(screw->getChildByAttribute("id", group), true);
    return juce::Drawable::createFromSVGString(svg->toString());
}

int pixelsFor(int designPixels, double physicalScale) {
    return static_cast<int>(std::ceil(designPixels * physicalScale - scaleEpsilon));
}

} // namespace

LevelerArt::LevelerArt()
    : meterFace_(parse(LevelerArtData::meter_plate_svg, LevelerArtData::meter_plate_svgSize)),
      backplate_(parse(LevelerArtData::backplate_svg, LevelerArtData::backplate_svgSize)) {
    const auto load = [this](Part part, const char *data, int size) {
        parts_[static_cast<std::size_t>(part)] = parse(data, size);
    };
    load(Part::Knob, LevelerArtData::knob_primary_svg, LevelerArtData::knob_primary_svgSize);
    load(Part::Switch, LevelerArtData::switch_svg, LevelerArtData::switch_svgSize);
    load(Part::Needle, LevelerArtData::meter_needle_svg, LevelerArtData::meter_needle_svgSize);
    parts_[static_cast<std::size_t>(Part::ScrewNut)] = parseScrewWithout({"head", "slot"});
    parts_[static_cast<std::size_t>(Part::ScrewHead)] = parseScrewWithout({"nut"});
}

void LevelerArt::drawPart(juce::Graphics &graphics, Part part, juce::Point<float> centre,
                          float degrees) const {
    const auto [canvas, designs] = geometryOf(part);
    parts_[static_cast<std::size_t>(part)]->draw(
        graphics, 1.0f,
        juce::AffineTransform::translation(-canvas / 2, -canvas / 2)
            .scaled(designs / canvas)
            .rotated(juce::degreesToRadians(degrees))
            .translated(centre));
}

LevelerArt::Plate LevelerArt::acquirePlate(int pixelWidth, int pixelHeight) {
    auto found = plates_.find(pixelWidth);
    if (found == plates_.end()) {
        // The platform's native image type: Direct2D cannot draw a plain software image reliably.
        Plate plate{juce::Image(juce::Image::ARGB, pixelWidth, pixelHeight, true), {}};
        {
            juce::Graphics graphics(plate.image);
            graphics.addTransform(
                juce::AffineTransform::scale(static_cast<float>(pixelWidth) / plateCanvasWidth,
                                             static_cast<float>(pixelHeight) / plateCanvasHeight));
            meterFace_->draw(graphics, 1.0f);
            backplate_->draw(graphics, 1.0f);
        }
        plate.edgeColour = plate.image.getPixelAt(pixelWidth / 2, 2);
        found = plates_.emplace(pixelWidth, CachedPlate{plate, 0}).first;
    }
    ++found->second.users;
    return found->second.plate;
}

void LevelerArt::releasePlate(int pixelWidth) {
    const auto found = plates_.find(pixelWidth);
    if (found != plates_.end() && --found->second.users == 0)
        plates_.erase(found);
}

PlateHolder::~PlateHolder() {
    if (width_ > 0)
        art_.releasePlate(width_);
}

void PlateHolder::useScale(double physicalScale) {
    // Rounded up, so the plate always covers the component; the rest is clipped.
    const int width = pixelsFor(LevelerArt::plateWidth, physicalScale);
    if (width == width_ || width <= 0)
        return;
    auto next = art_.acquirePlate(width, pixelsFor(LevelerArt::plateHeight, physicalScale));
    if (width_ > 0)
        art_.releasePlate(width_);
    plate_ = std::move(next);
    width_ = width;
}

} // namespace analog::leveler
