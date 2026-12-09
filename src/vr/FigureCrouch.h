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

// Whether Sam crouches, from his pawn's stance (game/EngineLayout.h,
// kPawnStance): 1 crouched - READ: the pawn's own "is it crouched" (its
// virtual +53Ch, 0x00BA3E20, which the scripts' PlayerIsInCrouch asks) is
// that word being 1. MEASURED (runs win-chasm-crouch of 2026-12-05): 1 from the
// mission's entry where Sam crouches, 0 with the left stick's press that stands
// him up, 1 again with the press that crouches him. Any other value (3 in
// cover - MEASURED in the headset's session of 2026-12-09, docs/engine.md)
// says nothing of it: the last known stays.
inline Crouch CrouchOfStance(bool stanceKnown, SInt32 stance, Crouch last) {
	if (!stanceKnown) {
		return last;
	}
	if (stance == 1) {
		return {true, true};
	}
	if (stance == 0) {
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

// How far the view is held up while the player's duck crouches Sam (metres).
// The framework's way holds it up by all Sam's eyes went down (`heightComp`):
// the view keeps the real head's height, and a duck of 8 cm - all it takes -
// leaves the view 8 cm under standing with Sam crouched 80 cm below it. SEEN
// in the headset (2026-12-09): "he ducks, but then the view goes up again as
// when standing" (MEASURED in that session's log: the view at 163 to 168
// units over a place that went from 100 to 57). With [VR] DuckLowersView the
// view is held up only by how far the player ducks for real (`duck`, the
// runtime's own account), so it stands at Sam's crouched eyes; a real crouch
// deeper than Sam's own takes it lower one to one, as before. The price: from
// the duck that crouches Sam down to a real crouch as deep as his, the head's
// way down moves the view no further.
inline float ViewHold(float heightComp, float duck, bool duckLowersView) {
	if (!(heightComp > 0.0f)) {
		return 0.0f;
	}
	if (!duckLowersView) {
		return heightComp;
	}
	const float real = duck > 0.0f ? duck : 0.0f;
	return real < heightComp ? real : heightComp;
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
