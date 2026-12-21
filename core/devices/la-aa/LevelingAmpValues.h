#pragma once

#include <array>

// Every circuit value and fitted constant of this device (spec §4 S1, S2, P1; variant V2). The tag
// in brackets is the source in the spec's list. Status words: PUBLISHED (printed on a document),
// DERIVED (calculated from published values), SIMULATED (output of the circuit simulation
// [SIM-1]), ASSUMED (no source for this unit), FITTED (chosen to meet a target) and FITTED TO
// PLUGIN: one set, fitted together to renders of another software model of this unit, so these are
// model constants and not part values. Change all of them from one fit, or none. The GAIN taper and
// everything behind the GAIN wiper are in AmplifierValues.h.
namespace analog::la_aa::values {

// S1 input transformer T1.
inline constexpr double inputTurnsRatio = 10.0; // PUBLISHED [FOR-14, MFR-3], secondary:primary
// DERIVED from the catalogue response curve [MFR-3], which is drawn for a 60k load. This unit loads
// T1 with about 43k, so its own response differs from that curve.
inline constexpr double inputPrimaryHenries = 3.4;
inline constexpr double inputPrimaryOhms = 59.0; // ASSUMED: published for another type of T1
// ASSUMED [SIM-1]: gives the catalogue's HF loss alone, so there is no leakage term.
inline constexpr double inputWindingFarads = 135.0e-12;

// S2 attenuator, PUBLISHED [SVC-2 p9] except the choice of R7.
inline constexpr double r5Ohms = 68.0e3;
inline constexpr double r6Ohms = 68.0e3;
// In circuit in LIMIT, shorted in COMPRESS. A selected part, drawn as 1 to 2.7 kohm [SCH-1].
// FITTED TO PLUGIN.
inline constexpr double r7Ohms = 1450.0;
inline constexpr double r1Ohms = 100.0e3;
inline constexpr double r2Ohms = 100.0e3;

// S2 cell, even-order bend: node C towards GAIN is v - cellEven * share * |v|, share = the cell's
// part of node C's conductance. FITTED TO PLUGIN, to its second harmonic.
inline constexpr double cellEven = 0.004;

// P1 first side-chain stage, V3 with both triodes in parallel: PUBLISHED [SVC-2 p9]. C8 is
// drawn as 0.03 uF; the value here is FITTED TO PLUGIN, to its treble.
inline constexpr double r31Ohms = 1.0e3;         // cathode
inline constexpr double r33Ohms = 220.0e3;       // plate load
inline constexpr double c8Farads = 0.0550618e-6; // across R31
inline constexpr double c9Farads = 0.02e-6;      // plate to R37
inline constexpr double c12Farads = 0.001e-6;    // across R37
// C6 with R30 from node S to ground, the bass lift. Drawn as 0.01 uF and 47k [SVC-2 p9], "adjusted
// for flat frequency response" [SVC-6]. FITTED TO PLUGIN, far from the drawn parts.
inline constexpr double c6Farads = 6.67393e-9;
inline constexpr double r30Ohms = 45.4002e3;
inline constexpr double r3Ohms = 1.0e6; // rear trimmer; its whole track loads node S
// Position of R3, the share of node S that reaches V4. It scales the drive and nothing else.
// FITTED TO PLUGIN.
inline constexpr double r3Share = 0.161833;
// HF side-chain control, 0 to 1 Mohm [SVC-2 p9]. The lower end is ours, not the circuit's: with
// almost 0 ohm across C12 the trapezoidal rule rings at Nyquist. 1 kohm is inaudible here.
inline constexpr double r37MinimumOhms = 1.0e3;
inline constexpr double r37MaximumOhms = 1.0e6;
// DERIVED: rounded datasheet-level small-signal values of the V3 pair.
inline constexpr double v3AmplificationFactor = 100.0;
inline constexpr double v3PlateOhms = 35.0e3;

// P1 panel driver V4: PUBLISHED [SVC-2 p9].
inline constexpr double supplyVolts = 275.0;
inline constexpr double r34Ohms = 22.0e3;    // plate load
inline constexpr double c11Farads = 0.01e-6; // plate to panel
// Across the panel. Drawn as 2.2 Mohm [SVC-2 p9]. FITTED TO PLUGIN, far from the drawn part.
inline constexpr double r8Ohms = 497.708e3;
// DERIVED: slope of the plate voltage at the simulated idle point [SIM-1], loaded by R34.
inline constexpr double v4Gain = -38.31387;
// The plate stops this far from idle, either way. It is the ceiling on gain reduction. The real
// stage bends earlier and not evenly. FITTED TO PLUGIN together with the light law.
inline constexpr double v4SwingVolts = 94.7654;
// Share of extra swing with an empty slow trap. Stands for whatever lets an onset through; not a
// known part. FITTED TO PLUGIN, to the first peak and the crest factor of a kick.
inline constexpr double v4OnsetReserve = 4.15808;
// DERIVED: plate resistance, datasheet level. In parallel with R34 it feeds C11 from 16k.
inline constexpr double v4PlateOhms = 60.0e3;
// FITTED TO PLUGIN. Similar panels measure 1.6 to 2.2 nF [PAPER-13].
inline constexpr double panelFarads = 1.19707e-9;

// Light law and S2 cell, spec §4 P1 and S2: the panel voltage above a soft threshold lights the
// cell, the light drives carriers, which fill two traps. v is the panel voltage.
//   x = |v| - V0;  over = s ln(1 + exp(x / s)), an exponential foot below V0 and x far above it
//   carriers g follow K over at the rate k and lose what the traps take
//   a trap holds M S:  dS/dt = e (g / h (1 - S) - S)
// FITTED TO PLUGIN.
inline constexpr double lightThresholdVolts = 21.7042; // V0
inline constexpr double lightKneeVolts = 2.74955;      // s
inline constexpr double lightSiemens = 6.65589e-5;     // K, siemens per V
inline constexpr double cellRate = 27.2858;            // k, 1/s
struct TrapValues {
    double emptyRate;    // e, 1/s
    double halfSiemens;  // h
    double storeSiemens; // M
};
inline constexpr TrapValues middleTrap{1.89884, 3.300404e-05, 3.126527e-04};
inline constexpr TrapValues slowTrap{16.3054, 1.628807e-04, 3.610664e-04};
// "Many megohms" [SVC-6]. FITTED to the third harmonic of a real unit at PEAK REDUCTION 0 [DATA-2]:
// without compression the nearly dark cell makes most of it.
inline constexpr double darkSiemens = 1.0e-7;

// R2 PEAK REDUCTION taper, straight lines between the points, relative to 100. FITTED TO PLUGIN;
// the line from 0 to 20 is ASSUMED.
struct TaperPoint {
    double dial;
    double wiper;
};
inline constexpr std::array<TaperPoint, 11> peakReductionTaper{{{0.0, 0.0},
                                                                {20.0, 0.01095},
                                                                {30.0, 0.02091},
                                                                {40.0, 0.03960},
                                                                {50.0, 0.06303},
                                                                {60.0, 0.10054},
                                                                {70.0, 0.21068},
                                                                {75.0, 0.34472},
                                                                {80.0, 0.47921},
                                                                {90.0, 0.77638},
                                                                {100.0, 1.0}}};

} // namespace analog::la_aa::values
