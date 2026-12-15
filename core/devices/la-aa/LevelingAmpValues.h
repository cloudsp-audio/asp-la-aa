#pragma once

#include <array>

// Every circuit value and fitted constant of this device (spec §4 S1, S2, P1; variant V2). The tag
// in brackets is the source in the spec's list. Status words: PUBLISHED (printed on a document),
// DERIVED (calculated from published values), SIMULATED (output of the circuit simulation
// [SIM-1]), ASSUMED (no source for this unit) and FITTED (chosen to meet a target). The GAIN taper
// and everything behind the GAIN wiper are in AmplifierValues.h.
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
// FITTED: the low end agrees best with the LIMIT takes of one real unit [DATA-1], whose own part is
// unknown.
inline constexpr double r7Ohms = 1.0e3;
inline constexpr double r1Ohms = 100.0e3;
inline constexpr double r2Ohms = 100.0e3;

// S2 cell: its current is G v (1 + a (sqrt(1 + (v / v1)^2) - 1)), a = cellBendAmount, v1 =
// cellBendVolts. Both FITTED to the odd harmonics of one real unit [PAPER-10], a in a 2nd round to
// H3 to H15 at +12 dBu and 3.69 dB of gain reduction.
inline constexpr double cellBendVolts = 0.68;
inline constexpr double cellBendAmount = 0.06;

// P1 first side-chain stage, V3 with both triodes in parallel: PUBLISHED [SVC-2 p9].
inline constexpr double r31Ohms = 1.0e3;      // cathode
inline constexpr double r33Ohms = 220.0e3;    // plate load
inline constexpr double c8Farads = 0.03e-6;   // across R31
inline constexpr double c9Farads = 0.02e-6;   // plate to R37
inline constexpr double c12Farads = 0.001e-6; // across R37
// C6 with R30 from node S to ground, the bass lift. Drawn as 0.01 uF and 47k [SVC-2 p9], "adjusted
// for flat frequency response" [SVC-6]. FITTED with the cell below, inside an ASSUMED +/-20 %.
inline constexpr double c6Farads = 10.35676e-9;
inline constexpr double r30Ohms = 56.28385e3;
inline constexpr double r3Ohms = 1.0e6; // rear trimmer; its whole track loads node S
// Position of R3, the share of node S that reaches V4. It scales the drive and nothing else. FITTED
// to the factory limiter curve [SVC-3 p8] with this R7 and cell, with that curve ASSUMED to be PEAK
// REDUCTION 100.
inline constexpr double r3Share = 0.2649632;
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
inline constexpr double r8Ohms = 2.2e6;      // across the panel
// SIMULATED idle point [SIM-1] with R35 220k and R36 1k, held fixed (no bias shift, no sag).
inline constexpr double v4CathodeVolts = 9.157;
inline constexpr double v4ScreenVolts = 132.56;
// Koren pentode law, FITTED [SIM-1] to one datasheet point (250 V, -12.5 V).
inline constexpr double v4AmplificationFactor = 9.57;
inline constexpr double v4Exponent = 1.35;
inline constexpr double v4CurrentDivisor = 2367.64;
inline constexpr double v4KneeSharpness = 48.31;
inline constexpr double v4PlateKneeVolts = 12.0;
// DERIVED: plate resistance, datasheet level. In parallel with R34 it feeds C11 from 16k.
inline constexpr double v4PlateOhms = 60.0e3;
// FITTED together with the light law below, to the treble of a real unit [DATA-2]. Similar panels
// measure 1.6 to 2.2 nF [PAPER-13].
inline constexpr double panelFarads = 1.291903e-9;

// Light law and S2 cell, spec §4 P1 and S2: moving charge lights the cell, the light drives
// carriers, which fill three traps. v is the panel voltage, P the charge inside the panel.
//   over = |v - P| - V0, not below 0;  dP/dt = a over^2 towards v;  light = |dP/dt| in V/us
//   carriers g follow K light at the rate k and lose what the traps take
//   the fast trap holds Mi g / (g + hi) at every moment
//   the others hold M S:  dS/dt = e (g / h (1 - S) - S)
// FITTED to gain reduction of two real units [DATA-1, DATA-2], to a burst on a third [PAPER-10] and
// to the factory limiter curve [SVC-3 p8], as one set with R7, R30, C6, r3Share, panelFarads and
// the PEAK REDUCTION taper: change all of them from one fit, or none. Model constants, not material
// values. That such panels get brighter with frequency is PUBLISHED [GE-EL, MFR-19]; that only
// moving charge lights is ASSUMED.
inline constexpr double lightThresholdVolts = 31.37995; // V0
inline constexpr double panelChargeRate = 81.72410;     // a, 1/(V s)
inline constexpr double lightSiemens = 0.01672639;      // K, siemens per V/us
inline constexpr double lightRate = 76.63729;           // k, 1/s
inline constexpr double trapHalfSiemens = 2.782142e-5;  // hi: carriers with half the fast trap full
inline constexpr double trapStoreSiemens = 3.012915e-4; // Mi: what the full fast trap hands back
struct TrapValues {
    double emptyRate;    // e, 1/s
    double halfSiemens;  // h
    double storeSiemens; // M
};
inline constexpr TrapValues middleTrap{1.445443, 7.230836e-7, 1.039117e-3};
inline constexpr TrapValues slowTrap{3.562406, 1.890226e-4, 2.732879e-3};
// "Many megohms" [SVC-6]. FITTED to the third harmonic of a real unit at PEAK REDUCTION 0 [DATA-2]:
// without compression the nearly dark cell makes most of it.
inline constexpr double darkSiemens = 1.0e-7;

// R2 PEAK REDUCTION taper, straight lines between the points, relative to 100. FITTED: the
// geometric middle of two real units [DATA-1, DATA-2], whose tapers differ by up to 1.5 times. 35,
// 45 and so on are interpolated, not measured, and the line from 0 to 20 is ASSUMED.
struct TaperPoint {
    double dial;
    double wiper;
};
inline constexpr std::array<TaperPoint, 17> peakReductionTaper{{{0.0, 0.0},
                                                                {20.0, 0.01143},
                                                                {30.0, 0.02972},
                                                                {35.0, 0.04056},
                                                                {40.0, 0.05536},
                                                                {45.0, 0.06742},
                                                                {50.0, 0.08211},
                                                                {55.0, 0.09735},
                                                                {60.0, 0.11541},
                                                                {65.0, 0.15053},
                                                                {70.0, 0.19632},
                                                                {75.0, 0.25442},
                                                                {80.0, 0.32611},
                                                                {85.0, 0.48238},
                                                                {90.0, 0.7164},
                                                                {95.0, 0.86622},
                                                                {100.0, 1.0}}};

} // namespace analog::la_aa::values
