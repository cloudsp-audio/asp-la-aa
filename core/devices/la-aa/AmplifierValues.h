#pragma once

#include "devices/la-aa/LevelingAmpValues.h"

#include <array>

// Circuit values of the line amplifier (spec §4 S3, S4, S5; variant V2), in the same form as
// LevelingAmpValues.h: the tag in brackets is the source in the spec's list. Two more status words
// here: MEASURED (on a real part, by the source) and CALCULATED (worked out in prepare()). Idle
// voltages, output resistance and the open-loop corners are CALCULATED, so they are not listed.
// The supply voltage and R1 are in LevelingAmpValues.h.
namespace analog::la_aa::amplifier_values {

// S3 voltage amplifier, PUBLISHED [SVC-2 p9].
inline constexpr double r9Ohms = 220.0e3;  // first plate
inline constexpr double r10Ohms = 1.5e3;   // first cathode
inline constexpr double r12Ohms = 470.0e3; // second grid leak
inline constexpr double r13Ohms = 220.0e3; // second plate
inline constexpr double r14Ohms = 2.7e3;   // second cathode
inline constexpr double r16Ohms = 68.0e3;  // supply to the rail of both stages
inline constexpr double c1Farads = 0.02e-6;
inline constexpr double c2Farads = 0.1e-6; // second plate to the upper output grid

// S4 output pair, PUBLISHED [SVC-2 p9].
inline constexpr double r15Ohms = 470.0e3; // upper grid to the output node
inline constexpr double r17Ohms = 10.0e3;  // upper plate
inline constexpr double r18Ohms = 1.0e3;   // upper cathode to the output node
inline constexpr double r19Ohms = 470.0e3; // lower grid leak
inline constexpr double r20Ohms = 1.0e3;   // lower cathode
inline constexpr double c5Farads = 10.0e-6;

// S4 feedback network, PUBLISHED [SVC-2 p9].
inline constexpr double r11Ohms = 68.0e3;  // node N to the first cathode
inline constexpr double r21Ohms = 100.0e3; // output node to node N
// As printed; OPEN (Q4.4): the printed DC marks fit 68k better.
inline constexpr double r22Ohms = 33.0e3;
inline constexpr double r22MinimumOhms = 20.0e3;
inline constexpr double r22MaximumOhms = 100.0e3;
// A trimmer, PUBLISHED as 50 to 380 pF. FITTED to the middle of the treble lift of two real units
// [DATA-1, DATA-2].
inline constexpr double c4Farads = 230.0e-12;
inline constexpr double c4MinimumFarads = 50.0e-12;
inline constexpr double c4MaximumFarads = 380.0e-12;

// Triode law: amps = 2 drive^exponent / currentDivisor, drive = (Vp / kneeSharpness)
// ln(1 + exp(kneeSharpness (1 / amplificationFactor + Vg / sqrt(kneeVoltsSquared + Vp^2)))).
struct TriodeLaw {
    double amplificationFactor;
    double exponent;
    double currentDivisor;
    double kneeSharpness;
    double kneeVoltsSquared;
    double gridOnsetVolts; // start of grid current, below
};
// FITTED [SIM-1] to the datasheet plate curves [MFR-4], [MFR-6], read by eye. The grid onset of the
// 12AX7 is DERIVED from another maker's sheet: the output at which 0.3 uA of grid current flows.
// The onset of the 12BH7 is ASSUMED [SIM-1].
// 12AX7:
inline constexpr TriodeLaw voltageTriode{117.186, 1.00067, 787.94, 528.999, 6443.68, -0.30};
// 12BH7:
inline constexpr TriodeLaw outputTriode{27.4927, 1.39708, 557.444, 63.2728, 2620.86, 0.1};

// Grid current: amps = gridPerveance (ln(1 + exp(s (Vg - gridOnsetVolts))) / s)^gridExponent,
// s = gridSharpness. These three are ASSUMED [SIM-1], the same for both tube types.
inline constexpr double gridPerveance = 8.0e-4;
inline constexpr double gridSharpness = 8.0;
inline constexpr double gridExponent = 1.5;

// ASSUMED at the simulation's value [SIM-1]: grid to plate of the second stage.
inline constexpr double gridPlateFarads = 1.7e-12;

// S5 output transformer T2 and its load.
// MEASURED [FOR-28, FOR-12]; the catalogue's impedances imply 5 [MFR-3].
inline constexpr double outputTurnsRatio = 5.5;
inline constexpr double outputPrimaryOhms = 1430.0;  // PUBLISHED [MFR-3]
inline constexpr double outputPrimaryHenries = 93.0; // DERIVED from the catalogue curve [MFR-3]
inline constexpr double outputSecondaryOhms = 57.0;  // ASSUMED; 90 is the other reading
// ASSUMED: a modern line input, as behind the recorded units [DATA-1, DATA-2]. The rating is 600
// ohm [SVC-1].
inline constexpr double loadOhms = 10.0e3;
inline constexpr double loadMinimumOhms = 600.0;
inline constexpr double loadMaximumOhms = 100.0e3;
// DERIVED: what the output node drives at mid-band, through C5 and T2.
constexpr double midBandLoadOhms(double terminalOhms) noexcept {
    return outputPrimaryOhms +
           outputTurnsRatio * outputTurnsRatio * (outputSecondaryOhms + terminalOhms);
}

// Limiter in front of the amplifier, not a part of the circuit. FITTED to the same software model's
// level, distortion and slow swing after loud bursts. Volts at the GAIN wiper: clean up to
// startVolts, never above topVolts.
struct LimiterSide {
    double startVolts;
    double topVolts;
};
inline constexpr LimiterSide limiterAboveZero{0.19731, 0.28317};
inline constexpr LimiterSide limiterBelowZero{0.16260, 0.30875};
// FITTED with it: gain into the amplifier, divided out again at the load.
inline constexpr double amplifierDrive = 0.87;

// GAIN taper, straight lines between the points: share of the track below the wiper. FITTED to the
// 1 kHz gain of another software model of this unit, which does not reach the top of the track.
inline constexpr std::array<values::TaperPoint, 11> gainTaper{{{0.0, 0.0},
                                                               {10.0, 0.00209},
                                                               {20.0, 0.0068},
                                                               {30.0, 0.01329},
                                                               {40.0, 0.02524},
                                                               {50.0, 0.0375},
                                                               {60.0, 0.05899},
                                                               {70.0, 0.12497},
                                                               {80.0, 0.26394},
                                                               {90.0, 0.47},
                                                               {100.0, 0.5429}}};

} // namespace analog::la_aa::amplifier_values
