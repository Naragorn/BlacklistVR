#pragma once

#include "core/Types.h"
#include "game/EngineTypes.h"

namespace blvr::vr {

// Sam's stance and height for the runtime's crouch by the player's own.
//
// The framework's runtime crouches the game's body when the player ducks for
// real, and stands it up again when the player stands (READ: its
// mechanics.rs, "Physical crouch"; on by default, its settings.toml's
// physical_crouch, a duck of 8 cm): it presses crouch where the game says
// the body does not crouch, and - for a crouch the duck made - again where it
// does. It goes by the game's state: GS_CROUCHED, and the eyes' height over
// the feet. Without them it took Sam for standing always: a duck pressed
// crouch, standing up pressed nothing, and Sam stayed down; a duck with Sam
// crouched already stood him up. With them it also holds the view at the real
// head's height while its duck crouches Sam (TrackingControl's height_comp:
// as far as Sam's eyes went down), so the view does not go down twice - once
// with the head, once with Sam's eyes it stands at (vr/ViewBase.h).
//
// Pure; tests/FigureCrouchTest.cpp.

struct Crouch {
	bool known = false;
	bool crouched = false;
};

// Whether Sam crouches, from what the game's camera is doing
// (game/EngineLayout.h, kCameraState): kind 2 with mode 2 (crouching) or 3
// (aiming from the crouch), kind 2 with mode 10 (standing, walking) or 11
// (aiming) - MEASURED: the left stick's press took the mode from 10 to 2
// (run win-chasm-hands of 2026-12-02), the Linux save's crouched checkpoint
// came up in 2 and went to 3 with the aim; the player's game of 2026-12-04
// in first person had 2 and 3 crouched. Every other camera - a blend
// between two (kind 4), cover, a climb, a menu - says nothing of it: the
// last known stays.
inline Crouch CrouchOfCamera(bool cameraKnown, SInt32 kind, SInt32 mode, Crouch last) {
	if (!cameraKnown || kind != 2) {
		return last;
	}
	if (mode == 2 || mode == 3) {
		return {true, true};
	}
	if (mode == 10 || mode == 11) {
		return {true, false};
	}
	return last;
}

// Sam's eyes over his feet, metres: from the middle of his eye bones down to
// the lower of his toes' bones (a few centimetres over the ground, DERIVED
// from the bones' names: Root, LeftFoot, LeftToe ...). 0 where not known.
inline float EyesOverFeet(bool known, float eyesZ, float leftToeZ, float rightToeZ, float unitsPerMetre) {
	if (!known || !(unitsPerMetre > 0.0f)) {
		return 0.0f;
	}
	const float feet = leftToeZ < rightToeZ ? leftToeZ : rightToeZ;
	const float metres = (eyesZ - feet) / unitsPerMetre;
	return metres > 0.0f ? metres : 0.0f;
}

// The eyes the view follows, from the figure's place: Sam's own, held up by
// the runtime's height compensation (metres; 0 but while its duck crouches
// him). Before the view's smoothing (vr/ViewBase.h, EyesFollow): the two go
// down and up together and their sum stays where the head is.
inline game::Vector EyesForView(const game::Vector& eyes, float heightComp, float unitsPerMetre) {
	const float lift = heightComp > 0.0f && unitsPerMetre > 0.0f ? heightComp * unitsPerMetre : 0.0f;
	return {eyes.x, eyes.y, eyes.z + lift};
}

}  // namespace blvr::vr
