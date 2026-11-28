#pragma once

#include "core/Types.h"
#include "game/Sites.h"

namespace blvr::vr {

// The field of view of the camera scene an eye is rendered with.
//
// The game builds a camera scene for every view it submits, from the field of
// view its camera asks for. For an eye that has to be the field of view both
// eyes are rendered with (vr/EyeProjection.h), whatever the camera asks and
// whatever another plugin makes of it for the frame's shape. The director
// says which while it submits an eye's view; the scene's constructor is given
// it here (game/Sites.h, SceneNodeFov2NearFar).
struct EyeSceneState {
	bool active = false;       // inside the submit of an eye's view (or the flush's)
	float degrees = 90.0f;     // the field of view both eyes are rendered with
	bool nearOnly = false;     // the view is shown to nobody: it sees no further than its near plane and a little
	void* viewport = nullptr;  // the player's viewport
	UInt32 thread = 0;         // the game's thread
	float pixelAspect = 1.0f;  // the last eye scene's (the camera scene, +300h): the next frustum is fitted with it
};

EyeSceneState& EyeScene();

// The constructor's detour and the tap behind its entry. False when the
// detour is missing: the eyes cannot be given their field of view.
bool InstallSceneFov(const game::SiteTable& sites);

}  // namespace blvr::vr
