// Writes AmplifierCurveTable.cpp, the ready-solved curve for the default values. Not part of the
// library. After any change to AmplifierValues.h, the curve grid or the solver, from this folder:
//   c++ -std=c++20 -O2 -DANALOG_SOLVE_AMPLIFIER_CURVE -I../../.. AmplifierCurveTable.cpp
//       ../AmplifierCurve.cpp -o generate && ./generate > ../AmplifierCurveTable.cpp
// To check the table without replacing it, compare that output with the file. The last bits depend
// on the compiler's math library; the stored table comes from MSVC x64.
#include "devices/la-aa/AmplifierCurve.h"

#include <cstdio>

int main() {
    using analog::la_aa::AmplifierCurve;
    AmplifierCurve curve;
    if (!curve.prepare(analog::la_aa::amplifier_values::r22Ohms))
        return 1;
    std::puts("// Made by generate/AmplifierCurveTable.cpp. Do not edit.\n"
              "#include \"devices/la-aa/AmplifierCurveTable.h\"\n\n"
              "namespace analog::la_aa {\n\n"
              "// clang-format off\n"
              "const ShiftedCurvePoint solvedAmplifierCurve[AmplifierCurve::pointCount] = {");
    for (const analog::la_aa::ShiftedCurvePoint &point : curve.points())
        std::printf("{{%a,%a},%a},\n", point.output.volts, point.output.slope, point.c2Amps);
    std::puts("};\n// clang-format on\n\n} // namespace analog::la_aa");
    return 0;
}
