#pragma once

// Expected values of the line amplifier tests. All of them are SIMULATED: our own nodal simulation
// of the drawing [SIM-1], not a measurement of a unit. Conditions:
//   - ideal source at the GAIN wiper, 600 ohm load, C4 150 pF
//   - T2 5.5:1, 1430 ohm and 93 H primary, 57 ohm secondary, linear
//   - 12AX7 and 12BH7 laws fitted to the datasheet plate curves, grid conduction assumed; it
//     starts at -0.30 V in the 12AX7 and +0.1 V in the 12BH7 (plan task la-aa-S3-S4-T21)
//   - harmonics: settled for 0.4 s at 1 kHz, 0.8 s at 50 Hz, 0.07 s at 5 kHz, 128 samples per cycle
// Levels are those of the fundamental at the load, 0 dBm = 0.7746 V rms.
#include <array>
#include <numbers>
#include <span>

namespace amplifier_reference {

inline constexpr double kZeroDbmPeakVolts = 0.7746 * std::numbers::sqrt2;
inline constexpr int kHighestHarmonic = 7;
inline constexpr double kLoadOhms = 600.0;
inline constexpr double kC4Farads = 150.0e-12;

struct IdleReference {
    double rail, firstPlate, firstCathode, secondPlate, secondCathode, upperPlate, outputNode,
        lowerCathode, feedbackNode;
};

// Open loop: change at the first grid to change at the output node, from idle. Mid-band: coupling
// capacitors at their idle voltage, rail and feedback node held.
struct CurveReference {
    double gridVolts;
    double outputVolts;
};

// Closed loop, wiper to load, small signal.
struct ResponseReference {
    double hz;
    double relativeDb; // re 1 kHz
    double degrees;
};

// The same simulation with C4 at 230 pF, the value the device ships with.
struct TrimmerReference {
    double r22Ohms;
    double hz;
    double at150Db, at230Db; // re 1 kHz
};

struct HarmonicReference {
    double hz;
    double levelDbm;
    double thdPercent;
    std::array<double, kHighestHarmonic - 1> dbc; // H2 to H7
};

struct Reference {
    double r22Ohms;
    IdleReference idle;
    double openLoopDb;      // slope of the curve at idle
    double feedbackWeight;  // (gm + gp) / gm of the first stage
    double firstStageOhms;  // source resistance into C1
    double secondStageGain; // grid to plate, magnitude
    double outputOhms;      // open loop, with the load on
    double gainDb;          // wiper to load at 1 kHz; wiper to output node is 16.2 dB more
    double onePercentDbm;   // level of 1 % THD at 1 kHz
    std::span<const CurveReference> curve;
    std::span<const ResponseReference> response;
    std::span<const HarmonicReference> gatedHarmonics;
    std::span<const HarmonicReference> recordedHarmonics;
};

inline constexpr CurveReference kCurve33k[] = {
    {-10, -77.1129},   {-1, -75.5019},    {-0.25, -67.0111}, {-0.15, -63.0238}, {-0.1, -59.3684},
    {-0.08, -57.0026}, {-0.06, -53.3238}, {-0.05, -50.4744}, {-0.04, -46.1498}, {-0.03, -38.7902},
    {-0.02, -27.1672}, {-0.01, -13.5871}, {-0.005, -6.7511}, {-0.002, -2.6879}, {-0.001, -1.3417},
    {0.001, 1.337},    {0.002, 2.6692},   {0.005, 6.6351},   {0.01, 13.135},    {0.02, 25.6668},
    {0.03, 37.4668},   {0.04, 48.3746},   {0.05, 58.1733},   {0.06, 66.5378},   {0.08, 71.9768},
    {0.1, 72.5802},    {0.15, 72.6856},   {0.25, 72.6864},   {1, 72.6864},      {10, 72.6864}};
inline constexpr ResponseReference kResponse33k[] = {
    {20.0, 0.44, 15.9},   {25.0, 0.28, 12.6},  {31.5, 0.17, 9.9},    {40.0, 0.11, 7.8},
    {50.0, 0.07, 6.2},    {63.0, 0.04, 4.9},   {80.0, 0.03, 3.9},    {100.0, 0.01, 3.1},
    {200.0, 0.00, 1.6},   {500.0, -0.00, 0.9}, {1000.0, -0.00, 0.8}, {2000.0, 0.01, 1.1},
    {5000.0, 0.04, 2.5},  {8000.0, 0.12, 3.8}, {10000.0, 0.18, 4.7}, {12500.0, 0.28, 5.8},
    {16000.0, 0.46, 7.2}, {20000.0, 0.71, 8.6}};
inline constexpr HarmonicReference kGated33k[] = {
    {1000.0, 3.998, 0.1133, {-58.9, -81.9, -107.3, -120.7, -133.9, -138.2}},
    {1000.0, 10.0, 0.2138, {-53.6, -67.9, -84.6, -92.5, -104.5, -115.9}},
    {1000.0, 16.0, 0.4558, {-56.0, -48.2, -56.5, -61.1, -69.0, -77.5}}};
inline constexpr HarmonicReference kRecorded33k[] = {
    {1000.0, 20.353, 4.623, {-34.8, -28.1, -49.0, -36.8, -50.1, -49.2}},
    {1000.0, 21.462, 18.65, {-17.8, -17.5, -38.8, -42.8, -35.2, -40.9}},
    {50.0, 3.992, 0.1119, {-59.0, -82.1, -107.0, -118.8, -136.8, -143.4}},
    {50.0, 9.991, 0.211, {-53.7, -68.0, -84.5, -92.6, -105.0, -117.7}},
    {50.0, 15.98, 0.4893, {-52.6, -48.1, -56.4, -61.4, -69.4, -77.9}},
    {50.0, 20.075, 2.992, {-40.9, -31.4, -52.7, -41.0, -55.7, -53.3}},
    {5000.0, 3.998, 0.116, {-58.7, -81.6, -106.1, -115.8, -129.7, -129.9}},
    {5000.0, 10.0, 0.2194, {-53.3, -67.6, -83.9, -91.2, -103.6, -116.9}},
    {5000.0, 15.997, 0.508, {-61.2, -47.0, -54.5, -59.2, -66.7, -75.0}},
    {5000.0, 20.002, 8.755, {-26.2, -23.4, -36.0, -34.0, -57.4, -49.3}}};

inline constexpr CurveReference kCurve68k[] = {
    {-10, -77.5359},   {-1, -75.9781},    {-0.25, -67.5009}, {-0.15, -63.4691}, {-0.1, -59.7411},
    {-0.08, -57.3056}, {-0.06, -53.4902}, {-0.05, -50.507},  {-0.04, -45.9363}, {-0.03, -38.2007},
    {-0.02, -26.5018}, {-0.01, -13.2266}, {-0.005, -6.5721}, {-0.002, -2.6169}, {-0.001, -1.3063},
    {0.001, 1.302},    {0.002, 2.5994},   {0.005, 6.463},    {0.01, 12.8},      {0.02, 25.0393},
    {0.03, 36.6018},   {0.04, 47.344},    {0.05, 57.0725},   {0.06, 65.5096},   {0.08, 71.5702},
    {0.1, 72.2709},    {0.15, 72.4043},   {0.25, 72.4054},   {1, 72.4054},      {10, 72.4054}};
inline constexpr ResponseReference kResponse68k[] = {
    {20.0, 0.45, 14.3},    {25.0, 0.29, 11.3},   {31.5, 0.18, 8.9},    {40.0, 0.11, 7.0},
    {50.0, 0.07, 5.6},     {63.0, 0.04, 4.5},    {80.0, 0.03, 3.5},    {100.0, 0.01, 2.9},
    {200.0, 0.00, 1.6},    {500.0, -0.00, 1.0},  {1000.0, 0.00, 1.2},  {2000.0, 0.01, 2.0},
    {5000.0, 0.08, 4.8},   {8000.0, 0.20, 7.5},  {10000.0, 0.31, 9.2}, {12500.0, 0.49, 11.3},
    {16000.0, 0.79, 14.0}, {20000.0, 1.20, 16.7}};
inline constexpr HarmonicReference kGated68k[] = {
    {1000.0, 3.999, 0.08595, {-61.3, -84.5, -110.9, -124.1, -135.9, -139.9}},
    {1000.0, 10.0, 0.1631, {-55.9, -70.6, -88.0, -95.6, -107.7, -118.8}},
    {1000.0, 16.001, 0.338, {-57.5, -51.0, -59.4, -63.8, -71.5, -79.5}}};
inline constexpr HarmonicReference kRecorded68k[] = {
    {1000.0, 20.315, 3.569, {-37.6, -30.4, -50.0, -38.1, -50.1, -47.8}},
    {1000.0, 21.421, 15.62, {-19.7, -18.8, -47.7, -48.8, -35.8, -38.6}},
    {50.0, 3.992, 0.08492, {-61.4, -84.8, -110.6, -122.2, -140.9, -150.3}},
    {50.0, 9.994, 0.1611, {-56.0, -70.8, -87.9, -95.8, -108.3, -120.8}},
    {50.0, 15.983, 0.3604, {-54.8, -50.9, -59.3, -64.2, -71.9, -80.0}},
    {50.0, 20.07, 2.319, {-43.2, -33.8, -55.5, -42.5, -57.9, -52.9}},
    {5000.0, 3.999, 0.08939, {-61.0, -84.0, -109.0, -118.8, -134.1, -132.2}},
    {5000.0, 10.0, 0.1703, {-55.5, -70.1, -86.9, -93.7, -106.3, -117.5}},
    {5000.0, 15.998, 0.3915, {-62.7, -49.3, -56.7, -61.0, -68.0, -75.6}},
    {5000.0, 19.997, 7.573, {-27.8, -24.8, -35.4, -33.5, -48.5, -53.1}}};

inline constexpr double kShippedC4Farads = 230.0e-12;
inline constexpr TrimmerReference kTrimmer[] = {{33000.0, 10000.0, 0.18, 0.38},
                                                {33000.0, 20000.0, 0.71, 1.44},
                                                {68000.0, 10000.0, 0.31, 0.66},
                                                {68000.0, 20000.0, 1.19, 2.34}};

inline constexpr Reference kReferences[] = {
    {33000.0,
     {214.038, 112.312, 1.087, 118.532, 1.172, 226.439, 102.454, 4.021, 18.915},
     62.538,
     1.00991,
     113415.0,
     36.88,
     313.1,
     30.296,
     17.9,
     kCurve33k,
     kResponse33k,
     kGated33k,
     kRecorded33k},
    {68000.0,
     {216.036, 121.536, 1.207, 119.767, 1.181, 226.727, 103.472, 4.060, 26.704},
     62.307,
     1.01016,
     113545.0,
     36.87,
     312.9,
     27.752,
     18.6,
     kCurve68k,
     kResponse68k,
     kGated68k,
     kRecorded68k}};

} // namespace amplifier_reference
