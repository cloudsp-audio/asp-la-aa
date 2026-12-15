// Aliasing of the whole device, side-chain, cell and output amplifier, inside the oversampling
// wrapper (plan task la-aa-S1-S2-T09). Limits: dsp-metrics "Aliasing", any non-harmonic product in
// 20 Hz to 20 kHz <= -90 dBc (pass) and <= -110 dBc (target). 2x, the default, and 4x are gated; 1x
// is reported.
//
// The device is time-invariant, so a settled steady input can only give harmonics and, for two
// tones, their sums and differences. Everything else in the spectrum is a fold at the sample rate.
#include "common/SpectrumAnalysis.h"
#include "devices/la-aa/LevelingAmp.h"
#include "devices/la-aa/LevelingAmpParameters.h"
#include "dsp/oversampling/OversampledDevice.h"
#include "dsp/oversampling/OversamplingFactor.h"
#include "signals/TestSignals.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <future>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numbers>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using analog::la_aa::LevelingAmp;
using analog::shared::OversampledDevice;
using analog::shared::OversamplingFactor;
using analog_test::dbToGain;
using analog_test::gainToDb;

namespace {

constexpr double kPassDbc = -90.0;
constexpr double kTargetDbc = -110.0;
constexpr double kBandLowHz = 20.0;
constexpr double kBandHighHz = 20000.0;
constexpr int kBlock = 512;
constexpr std::int64_t kWindow = 16384;
// The gain must stand still before a spectrum means anything. The cell needs seconds; the floor
// check in every case proves that this is long enough.
constexpr double kSettleSeconds = 10.0;
constexpr double kHostRates[] = {44100.0, 48000.0, 96000.0};

struct Setting {
    const char *name;
    double peakReduction;
    double gain;
    bool limit;
};
// dsp-metrics asks for the spec default and the heaviest setting. The spec names no heaviest one;
// this is every dial fully up, the deepest gain reduction.
constexpr Setting kGated[] = {{"default", 40.0, 50.0, false}, {"all dials up", 100.0, 100.0, true}};
// Which part folds: without light only the amplifier is nonlinear; with the GAIN dial low the
// amplifier stays linear and only the side-chain and the cell remain.
constexpr Setting kAmplifierOnly{"amplifier only (PEAK REDUCTION 0)", 0.0, 50.0, false};
constexpr Setting kCellOnly{"cell only (PEAK REDUCTION 60, GAIN 15)", 60.0, 15.0, false};

std::unique_ptr<OversampledDevice> makeDevice(OversamplingFactor factor, double hostRate,
                                              const Setting &setting) {
    std::vector<std::string_view> ids;
    for (const auto &info : analog::la_aa::parameterInfo)
        ids.push_back(info.id);
    auto device =
        std::make_unique<OversampledDevice>([] { return std::make_unique<LevelingAmp>(); }, ids);
    // Before prepare(), so nothing glides or switches during the run.
    device->setParameter("peak_reduction", setting.peakReduction);
    device->setParameter("gain", setting.gain);
    device->setParameter("mode", setting.limit ? 1.0 : 0.0);
    device->setTarget(factor, 0, analog::shared::SwitchKind::Immediate);
    device->prepare(hostRate, kBlock, 1);
    return device;
}

// Runs signal(n) through the device and returns what follows the settling time.
template <class Signal>
std::vector<float> settledOutput(OversampledDevice &device, double hostRate, std::int64_t wanted,
                                 const Signal &signal) {
    const std::int64_t settle =
        static_cast<std::int64_t>(std::ceil(kSettleSeconds * hostRate / kWindow)) * kWindow;
    std::vector<float> samples;
    std::vector<float> block(kBlock);
    for (std::int64_t start = 0; start < settle + wanted; start += kBlock) {
        for (int i = 0; i < kBlock; ++i)
            block[static_cast<std::size_t>(i)] = static_cast<float>(signal(start + i));
        float *channel = block.data();
        device.process(&channel, 1, kBlock);
        if (start >= settle)
            samples.insert(samples.end(), block.begin(), block.end());
    }
    return samples;
}

double coherentSine(std::int64_t bin, std::int64_t sample) {
    return std::sin(2.0 * std::numbers::pi * static_cast<double>((bin * sample) % kWindow) /
                    static_cast<double>(kWindow));
}

struct Product {
    double toneHz = 0.0;
    double dbc = -400.0;
    double hz = 0.0;
    double floorDbc = -400.0; // change from one window to the next: what the method cannot resolve
};

template <class IsGenuine>
Product worstProduct(const std::vector<float> &twoWindows, double hostRate, std::int64_t toneBin,
                     const IsGenuine &isGenuine) {
    const auto count = static_cast<std::size_t>(kWindow);
    const double binHz = hostRate / static_cast<double>(kWindow);
    const std::vector<double> spectrum = analog_test::magnitudeSpectrum(twoWindows.data(), count);
    std::vector<float> change(count);
    for (std::size_t i = 0; i < count; ++i)
        change[i] = twoWindows[count + i] - twoWindows[i];
    const std::vector<double> drift = analog_test::magnitudeSpectrum(change.data(), count);

    double worst = 0.0, floor = 0.0;
    Product product;
    for (std::size_t k = 1; k < spectrum.size(); ++k) {
        const double hz = static_cast<double>(k) * binHz;
        if (hz < kBandLowHz || hz > kBandHighHz)
            continue;
        floor = std::max(floor, drift[k]);
        if (!isGenuine(static_cast<std::int64_t>(k)) && spectrum[k] > worst) {
            worst = spectrum[k];
            product.hz = hz;
        }
    }
    const double tone = spectrum[static_cast<std::size_t>(toneBin)];
    product.toneHz = static_cast<double>(toneBin) * binHz;
    product.dbc = gainToDb(worst / tone + 1e-20);
    product.floorDbc = gainToDb(floor / tone + 1e-20);
    return product;
}

Product measureTone(OversamplingFactor factor, double hostRate, const Setting &setting,
                    std::int64_t bin, double peak) {
    const auto device = makeDevice(factor, hostRate, setting);
    const std::vector<float> out =
        settledOutput(*device, hostRate, 2 * kWindow,
                      [&](std::int64_t n) { return peak * coherentSine(bin, n); });
    return worstProduct(out, hostRate, bin, [bin](std::int64_t k) { return k % bin == 0; });
}

// 0 dBFS steps to 20 kHz, each moved by up to 3 % and 3 dB (dsp-metrics anti-gaming rule 2), on odd
// bins so that a fold cannot hide under a harmonic.
struct Tone {
    std::int64_t bin;
    double offsetDb;
};
std::vector<Tone> toneSweep(double hostRate, analog_test::Rng &rng) {
    const double binHz = hostRate / static_cast<double>(kWindow);
    std::vector<Tone> tones;
    for (const double centre :
         {50.0,   100.0,  250.0,  500.0,  1000.0,  1250.0,  1600.0,  2000.0,  2500.0,  3150.0,
          4000.0, 5000.0, 6300.0, 8000.0, 10000.0, 12500.0, 14000.0, 16000.0, 18000.0, 20000.0}) {
        const double hz = std::min(centre * rng.uniform(0.97, 1.03), kBandHighHz - 2.0 * binHz);
        tones.push_back(
            {2 * static_cast<std::int64_t>(hz / (2.0 * binHz)) + 1, rng.uniform(-3.0, 3.0)});
    }
    return tones;
}

template <class Result, class Item, class Work>
std::vector<Result> inParallel(const std::vector<Item> &items, const Work &work) {
    constexpr std::size_t workers = 4;
    std::vector<Result> results(items.size());
    std::vector<std::future<void>> running;
    for (std::size_t worker = 0; worker < workers; ++worker)
        running.push_back(std::async(std::launch::async, [&, worker] {
            for (std::size_t i = worker; i < items.size(); i += workers)
                results[i] = work(items[i]);
        }));
    for (std::future<void> &one : running)
        one.get();
    return results;
}

Product worstOfSweep(OversamplingFactor factor, double hostRate, const Setting &setting,
                     double levelDbfs, double highestHz = kBandHighHz) {
    analog_test::Rng rng((0x7109ull ^ Catch::getSeed()) + static_cast<std::uint64_t>(hostRate));
    std::vector<Tone> tones = toneSweep(hostRate, rng);
    std::erase_if(tones, [&](const Tone &tone) {
        return static_cast<double>(tone.bin) * hostRate / kWindow > highestHz;
    });
    Product worst;
    double floorDbc = -400.0;
    for (const Product &one : inParallel<Product>(tones, [&](const Tone &tone) {
             return measureTone(factor, hostRate, setting, tone.bin,
                                dbToGain(levelDbfs + tone.offsetDb));
         })) {
        floorDbc = std::max(floorDbc, one.floorDbc);
        if (one.dbc > worst.dbc)
            worst = one;
    }
    worst.floorDbc = floorDbc;
    return worst;
}

std::ostream &report(OversamplingFactor factor, double hostRate) {
    return std::cout << std::fixed << std::setprecision(1) << "[la_aa_aliasing] "
                     << analog::shared::factorValue(factor) << "x, " << hostRate / 1000.0
                     << " kHz, ";
}

const char *verdict(double dbc) {
    return dbc <= kTargetDbc ? "pass, target met" : dbc <= kPassDbc ? "pass" : "FAIL";
}

void checkProduct(const Product &product, bool gated) {
    CHECK(product.floorDbc < kPassDbc); // else the result says nothing
    INFO("worst product " << product.dbc << " dBc at " << product.hz << " Hz, tone "
                          << product.toneHz << " Hz");
    if (gated)
        CHECK(product.dbc <= kPassDbc);
}

void runSweeps(OversamplingFactor factor, bool gated) {
    for (const double hostRate : kHostRates)
        for (const Setting &setting : kGated) {
            const Product worst = worstOfSweep(factor, hostRate, setting, 0.0);
            report(factor, hostRate)
                << "0 dBFS tones, " << setting.name << ": " << worst.dbc << " dBc at " << worst.hz
                << " Hz (tone " << worst.toneHz << " Hz), floor " << worst.floorDbc
                << " dBc: " << verdict(worst.dbc) << "\n";
            INFO("host rate " << hostRate << ", 0 dBFS, " << setting.name);
            checkProduct(worst, gated);
        }
    // Records: the same at a normal level, per part, and for tones that music is made of.
    constexpr double hostRate = 48000.0, normalDbfs = -18.0;
    for (const Setting &setting : {kGated[0], kAmplifierOnly, kCellOnly})
        for (const double levelDbfs : {0.0, normalDbfs})
            for (const double highestHz : {kBandHighHz, 5000.0}) {
                const Product worst = worstOfSweep(factor, hostRate, setting, levelDbfs, highestHz);
                report(factor, hostRate)
                    << "record, " << levelDbfs << " dBFS tones up to " << highestHz << " Hz, "
                    << setting.name << ": " << worst.dbc << " dBc at " << worst.hz << " Hz (tone "
                    << worst.toneHz << " Hz)\n";
            }
}

// 19 and 20 kHz, 1 kHz apart. Both are moved off the 1 kHz grid by 50 bins, so a genuine product
// m f1 + n f2 lies at j d + (m + n) shift. In the audio band that means m + n of -1, 0 or 1: any
// other sum needs an order above 15. A fold has another remainder and stands alone.
void runTwinTones(OversamplingFactor factor, bool gated) {
    for (const double hostRate : kHostRates)
        for (const Setting &setting : kGated)
            for (const double levelDbfs : {0.0, -12.0}) {
                constexpr std::int64_t shift = -50;
                const double binHz = hostRate / static_cast<double>(kWindow);
                const std::int64_t spacing =
                    2 * static_cast<std::int64_t>(1000.0 / (2.0 * binHz)) + 1;
                const std::int64_t low = 19 * spacing + shift, high = 20 * spacing + shift;
                std::set<std::int64_t> genuine;
                for (std::int64_t j = -24; j <= 24; ++j)
                    for (const std::int64_t sum : {-1, 0, 1})
                        genuine.insert(std::abs(j * spacing + sum * shift));

                const auto device = makeDevice(factor, hostRate, setting);
                const double peak = 0.5 * dbToGain(levelDbfs);
                const std::vector<float> out =
                    settledOutput(*device, hostRate, 2 * kWindow, [&](std::int64_t n) {
                        return peak * (coherentSine(low, n) + coherentSine(high, n));
                    });
                const Product worst = worstProduct(
                    out, hostRate, low, [&](std::int64_t k) { return genuine.contains(k); });
                report(factor, hostRate)
                    << "19 + 20 kHz at " << levelDbfs << " dBFS peak, " << setting.name << ": "
                    << worst.dbc << " dBc at " << worst.hz << " Hz, floor " << worst.floorDbc
                    << " dBc: " << verdict(worst.dbc) << "\n";
                INFO("host rate " << hostRate << ", 19 + 20 kHz, " << levelDbfs << " dBFS, "
                                  << setting.name);
                checkProduct(worst, gated);
            }
}

// The light follows |v|, so it holds every even harmonic. Close to f = internal rate / 2k the one
// of order 2k folds to almost 0 Hz, where the cell follows it and the gain swings slowly.
// Peak-to-peak gain swing in dB over 2 s of a tone.
double gainSwingDb(OversamplingFactor factor, double hostRate, const Setting &setting, double hz,
                   double peak) {
    const auto device = makeDevice(factor, hostRate, setting);
    const double step = 2.0 * std::numbers::pi * hz / hostRate;
    const auto tone = [step](std::int64_t n) { return step * static_cast<double>(n); };
    const auto wanted =
        static_cast<std::int64_t>(std::ceil(2.1 * hostRate / kBlock)) * std::int64_t{kBlock};
    const std::vector<float> out = settledOutput(
        *device, hostRate, wanted, [&](std::int64_t n) { return peak * std::sin(tone(n)); });

    const std::size_t window = analog_test::samplesFor(hostRate, 0.05);
    double lowest = 1e9, highest = -1e9;
    for (std::size_t from = 0; from + window <= out.size(); from += window / 2) {
        analog_test::Complex sum(0.0, 0.0);
        for (std::size_t i = 0; i < window; ++i) {
            const double hann = 1.0 - std::cos(2.0 * std::numbers::pi * static_cast<double>(i) /
                                               static_cast<double>(window));
            sum += hann * static_cast<double>(out[from + i]) *
                   std::polar(1.0, -tone(static_cast<std::int64_t>(from + i)));
        }
        const double levelDb = gainToDb(std::abs(sum));
        lowest = std::min(lowest, levelDb);
        highest = std::max(highest, levelDb);
    }
    return highest - lowest;
}

// Level of each of the two sidebands that a sinusoidal swing of this size makes.
double sidebandDbc(double swingDb) {
    return gainToDb(swingDb / (4.0 * 20.0 / std::numbers::ln10) + 1e-20);
}

struct Swing {
    double hz = 0.0;
    int order = 0;
    double swingDb = 0.0;
    double nearbyDb = 0.0; // the same tone 1 % higher, where no fold is slow: the floor
};

Swing worstSwing(OversamplingFactor factor, double hostRate, const Setting &setting,
                 double levelDbfs) {
    constexpr double beatHz = 2.0;
    std::vector<Swing> tones;
    for (int order = 2; order <= 40; order += 2) {
        const double hz =
            (hostRate * analog::shared::factorValue(factor) + beatHz) / static_cast<double>(order);
        if (hz >= 5000.0 && hz <= kBandHighHz)
            tones.push_back({hz, order});
    }
    const std::vector<Swing> measured = inParallel<Swing>(tones, [&](Swing tone) {
        const double peak = dbToGain(levelDbfs);
        tone.swingDb = gainSwingDb(factor, hostRate, setting, tone.hz, peak);
        tone.nearbyDb = gainSwingDb(factor, hostRate, setting, 1.01 * tone.hz, peak);
        return tone;
    });
    return *std::max_element(measured.begin(), measured.end(),
                             [](const Swing &a, const Swing &b) { return a.swingDb < b.swingDb; });
}

void runGainSwing(OversamplingFactor factor, bool gated) {
    for (const double hostRate : kHostRates)
        for (const Setting &setting : {kGated[0], kGated[1], kAmplifierOnly, kCellOnly})
            for (const double levelDbfs : {0.0, -18.0}) {
                const bool onePart =
                    setting.name == kAmplifierOnly.name || setting.name == kCellOnly.name;
                const bool gate = gated && levelDbfs == 0.0 && !onePart;
                const Swing worst = worstSwing(factor, hostRate, setting, levelDbfs);
                const double dbc = sidebandDbc(worst.swingDb);
                report(factor, hostRate)
                    << "slow gain swing, " << levelDbfs << " dBFS, " << setting.name << ": "
                    << std::setprecision(4) << worst.swingDb << " dB peak to peak at " << worst.hz
                    << " Hz (internal rate / " << worst.order << "), sidebands "
                    << std::setprecision(1) << dbc << " dBc; 1 % higher " << std::setprecision(4)
                    << worst.nearbyDb << " dB" << (gate ? ": " : " (record): ") << verdict(dbc)
                    << "\n";
                INFO("host rate " << hostRate << ", " << levelDbfs << " dBFS, " << setting.name
                                  << ", tone " << worst.hz << " Hz: gain swings " << worst.swingDb
                                  << " dB, sidebands " << dbc << " dBc");
                if (gate)
                    CHECK(dbc <= kPassDbc);
            }
}

} // namespace

TEST_CASE("la_aa_aliasing: tones, 1x (report)", "[aliasing_1x]") {
    runSweeps(OversamplingFactor::x1, false);
}
TEST_CASE("la_aa_aliasing: 19 + 20 kHz, 1x (report)", "[aliasing_1x]") {
    runTwinTones(OversamplingFactor::x1, false);
}
TEST_CASE("la_aa_aliasing: slow gain swing, 1x (report)", "[aliasing_1x]") {
    runGainSwing(OversamplingFactor::x1, false);
}
TEST_CASE("la_aa_aliasing: tones, 2x", "[aliasing_2x]") { runSweeps(OversamplingFactor::x2, true); }
TEST_CASE("la_aa_aliasing: 19 + 20 kHz, 2x", "[aliasing_2x]") {
    runTwinTones(OversamplingFactor::x2, true);
}
TEST_CASE("la_aa_aliasing: slow gain swing, 2x", "[aliasing_2x]") {
    runGainSwing(OversamplingFactor::x2, true);
}
TEST_CASE("la_aa_aliasing: tones, 4x", "[aliasing_4x]") { runSweeps(OversamplingFactor::x4, true); }
TEST_CASE("la_aa_aliasing: 19 + 20 kHz, 4x", "[aliasing_4x]") {
    runTwinTones(OversamplingFactor::x4, true);
}
TEST_CASE("la_aa_aliasing: slow gain swing, 4x", "[aliasing_4x]") {
    runGainSwing(OversamplingFactor::x4, true);
}
