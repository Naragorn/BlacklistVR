#pragma once

#include "core/Types.h"

namespace blvr::vr {

// The game's camera blend (vr/TurnHold.h has the decisions): what a blend
// goes to, and ending it the game's own way. `state`: the camera's state
// object (game/EngineLayout.h, kCameraState); its kind is read by the caller.

// The kind of the state a blend goes to; -1 where it cannot be read.
int BlendTarget(void* state);

// Ends a blend at once: its share of the way set to the whole, as the game's
// constructor does for a blend of no length; the game's update then hands the
// camera to the state it blended to. False where it cannot be written.
bool EndBlend(void* state);

}  // namespace blvr::vr
