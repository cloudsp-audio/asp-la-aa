#pragma once

#include <array>
#include <cstddef>
#include <string_view>

// Spec §3 "Parameter IDs".
namespace analog::la_aa {

enum Parameter : std::size_t { peakReduction, gain, mode, sidechainHf, parameterCount };

struct ParameterInfo {
    std::string_view id;
    double minimum;
    double maximum;
    double defaultValue;
};

// peak_reduction and gain as dial positions 0..100, mode 0 (Compress) or 1 (Limit), sidechain_hf
// as a dial position from 0 (flat) to 10 (least bass in the side-chain). The initial values
// give no reduction and a gain of 4.6 dB at 1 kHz; unity gain is near GAIN 20.
inline constexpr std::array<ParameterInfo, parameterCount> parameterInfo{{
    {"peak_reduction", 0.0, 100.0, 0.0},
    {"gain", 0.0, 100.0, 28.0},
    {"mode", 0.0, 1.0, 0.0},
    {"sidechain_hf", 0.0, 10.0, 0.0},
}};

} // namespace analog::la_aa
