// CHANGE GUARD, not a hardware target (decision item 68). The expected numbers below were copied
// from core/devices/la-aa/AmplifierCurveTable.cpp as committed on 2026-12-21. They only say "the
// stored amplifier curve has not changed". If the table is regenerated on purpose, update these
// numbers in the same change and say why; if it changed by accident, this test is the alarm.
#include "devices/la-aa/AmplifierCurveTable.h"

#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>

namespace {

using analog::la_aa::AmplifierCurve;
using analog::la_aa::ShiftedCurvePoint;
using analog::la_aa::solvedAmplifierCurve;

struct PinnedPoint {
    std::size_t index;
    double volts;
    double slope;
    double c2Amps;
};

constexpr std::size_t pinnedPointCount = 11538;

constexpr PinnedPoint pinnedPoints[] = {
    {0, -0x1.05610a9f4a92cp+6, 0x1.197924b5cf6b3p+5, -0x1.66bae53e7b8a4p-17},
    {999, 0x1.405f8fec51554p+6, 0x1.2f4994dd2dfa8p-16, 0x1.055ea05755653p-14},
    {4999, -0x1.5965e6fd517f1p+6, 0x1.ea12ebde4f74ap-15, -0x1.727b4941a75afp-16},
    {5768, 0x1.d5db573705cbcp+5, 0x1.782b36cd79390p+9, 0x1.1e2a798b98025p-17},
    {9999, -0x1.78ef2b125decap+6, 0x0.0000000000000p+0, -0x1.4166c4372d5e0p-15},
    {11537, -0x1.657561ba0bf52p+6, 0x1.57de437762a4cp+4, -0x1.b6ebd28619a40p-16},
};

// FNV-1a over the bit patterns of every stored double, so a change anywhere in the table is seen,
// not only at the pinned rows.
constexpr std::uint64_t pinnedTableHash = 0xdf759c0a0d5cbc8dull;

std::uint64_t tableHash() {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    const auto mix = [&hash](double value) {
        const auto bits = std::bit_cast<std::uint64_t>(value);
        for (int byte = 0; byte < 8; ++byte) {
            hash ^= (bits >> (8 * byte)) & 0xffu;
            hash *= 0x100000001b3ull;
        }
    };
    for (const ShiftedCurvePoint &point : solvedAmplifierCurve) {
        mix(point.output.volts);
        mix(point.output.slope);
        mix(point.c2Amps);
    }
    return hash;
}

} // namespace

TEST_CASE("Stored amplifier curve keeps its size", "[la_aa_amp_curve_table_guard]") {
    CHECK(AmplifierCurve::pointCount == pinnedPointCount);
    CHECK(std::size(solvedAmplifierCurve) == pinnedPointCount);
}

TEST_CASE("Stored amplifier curve keeps its pinned points bit for bit",
          "[la_aa_amp_curve_table_guard]") {
    for (const PinnedPoint &pinned : pinnedPoints) {
        INFO("point " << pinned.index);
        const ShiftedCurvePoint &stored = solvedAmplifierCurve[pinned.index];
        CHECK(std::bit_cast<std::uint64_t>(stored.output.volts) ==
              std::bit_cast<std::uint64_t>(pinned.volts));
        CHECK(std::bit_cast<std::uint64_t>(stored.output.slope) ==
              std::bit_cast<std::uint64_t>(pinned.slope));
        CHECK(std::bit_cast<std::uint64_t>(stored.c2Amps) ==
              std::bit_cast<std::uint64_t>(pinned.c2Amps));
    }
}

TEST_CASE("Stored amplifier curve keeps its whole-table hash", "[la_aa_amp_curve_table_guard]") {
    CHECK(tableHash() == pinnedTableHash);
}
