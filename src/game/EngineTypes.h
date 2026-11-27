#pragma once

#include "core/Types.h"

namespace blvr::game {

// The engine's plain value types (Unreal Engine 2 lineage), as the scene
// constructors take them: a position in world units and a rotation in the
// engine's angle units, 65536 to the full turn. Read in the first camera
// scene constructor (0x005ACB60): the rotation's first two members index a
// 16384-entry sine table after ">> 2 & 0x3FFF", and the direction built from
// them is (cos p * cos y, cos p * sin y, sin p) - pitch first, yaw second.
struct Vector {
	float x, y, z;
};

struct Rotator {
	SInt32 pitch, yaw, roll;
};

static_assert(sizeof(Vector) == 12, "an engine vector is three floats");
static_assert(sizeof(Rotator) == 12, "an engine rotation is three 32-bit integers");

constexpr float kRotatorUnitsPerTurn = 65536.0f;
constexpr float kPi = 3.14159265358979323846f;

inline float RotatorUnitsToDegrees(SInt32 units) { return static_cast<float>(units) * (360.0f / kRotatorUnitsPerTurn); }
inline float RotatorUnitsToRadians(SInt32 units) { return static_cast<float>(units) * (2.0f * kPi / kRotatorUnitsPerTurn); }
inline SInt32 DegreesToRotatorUnits(float degrees) {
	const float units = degrees * (kRotatorUnitsPerTurn / 360.0f);
	return static_cast<SInt32>(units >= 0.0f ? units + 0.5f : units - 0.5f);
}

}  // namespace blvr::game
