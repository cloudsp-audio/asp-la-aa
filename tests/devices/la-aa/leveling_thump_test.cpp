// The slow swing that a loud burst leaves at the output, as the plugin runs by default (2x),
// against the reference plugin. Reader of the measurement: a 4th-order Butterworth low pass at
// 200 Hz, run forwards and backwards, then the peak from 10 to 300 ms after the burst.
#include "devices/la-aa/LevelingAmpParameters.h"
#include "devices/la-aa/LevelingMeter.h"
#include "dsp/oversampling/OversampledDevice.h"
#include "dsp/oversampling/OversamplingFactor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string_view>
#include <vector>

using analog::shared::OversampledDevice;
using analog::shared::OversamplingFactor;
using analog_test::samplesFor;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kRate = 48000.0;
constexpr double kLead = 0.3;
constexpr double kBurst = 0.1;
constexpr double kTail = 2.0;
constexpr double kReferenceDb = -40.0; // measured on the reference plugin, dBFS peak
constexpr double kLimitDb = 3.0;

std::vector<double> burstThroughPlugin() {
    std::vector<std::string_view> ids;
    for (const auto &info : analog::la_aa::parameterInfo)
        ids.push_back(info.id);
    OversampledDevice device([] { return std::make_unique<analog::la_aa::LevelingAmp>(); }, ids);
    device.setParameter("peak_reduction", 0.0);
    device.setParameter("gain", 30.0);
    device.setParameter("mode", 0.0);
    device.setTarget(static_cast<OversamplingFactor>(2), 0, analog::shared::SwitchKind::Immediate);
    device.prepare(kRate, 512, 1);

    std::vector<float> samples(samplesFor(kRate, kLead + kBurst + kTail), 0.0f);
    const std::size_t on = samplesFor(kRate, kLead);
    const std::vector<float> burst =
        analog_test::sine(kRate, samplesFor(kRate, kBurst), 1000.0, 1.0);
    std::copy(burst.begin(), burst.end(), samples.begin() + static_cast<std::ptrdiff_t>(on));
    for (std::size_t done = 0; done < samples.size(); done += 512) {
        float *channel = samples.data() + done;
        device.process(&channel, 1,
                       static_cast<int>(std::min<std::size_t>(512, samples.size() - done)));
    }
    return {samples.begin(), samples.end()};
}

void lowPass(std::vector<double> &samples, double hz, double q) {
    const double w = 2.0 * std::numbers::pi * hz / kRate;
    const double alpha = std::sin(w) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    const double b = 0.5 * (1.0 - std::cos(w)) / a0;
    const double a1 = -2.0 * std::cos(w) / a0;
    const double a2 = (1.0 - alpha) / a0;
    double s1 = 0.0;
    double s2 = 0.0;
    for (double &x : samples) {
        const double y = b * x + s1;
        s1 = 2.0 * b * x - a1 * y + s2;
        s2 = b * x - a2 * y;
        x = y;
    }
}

} // namespace

TEST_CASE("la_aa_thump: slow swing after a loud burst", "[gate][measured]") {
    std::vector<double> slow = burstThroughPlugin();
    for (int direction = 0; direction < 2; ++direction) {
        lowPass(slow, 200.0, 0.5 / std::cos(std::numbers::pi / 8.0));
        lowPass(slow, 200.0, 0.5 / std::cos(3.0 * std::numbers::pi / 8.0));
        std::reverse(slow.begin(), slow.end());
    }
    const std::size_t off = samplesFor(kRate, kLead + kBurst);
    double peak = 0.0;
    for (std::size_t i = off + samplesFor(kRate, 0.01); i < off + samplesFor(kRate, 0.3); ++i)
        peak = std::max(peak, std::abs(slow[i]));
    CHECK_THAT(analog_test::gainToDb(peak), WithinAbs(kReferenceDb, kLimitDb));
}
