#pragma once

#include "devices/la-aa/AmplifierCurve.h"

namespace analog::la_aa {

// The points that AmplifierCurve solves for the default R22 and load, stored because solving them
// takes most of a plugin's load time.
extern const ShiftedCurvePoint solvedAmplifierCurve[AmplifierCurve::pointCount];

} // namespace analog::la_aa
