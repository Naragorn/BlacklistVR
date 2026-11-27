#pragma once

#include "core/Settings.h"
#include "game/Sites.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// The hooks of head-gaze aiming (vr/GazeAim.h) and of the plugin's own key,
// on the game's side of things:
//   - the tick's start: whether the gaze aims this tick, and with which head;
//   - the game's question where its camera looks: answered with the gaze;
//   - the game's reckoning of which way the player walks: kept the camera's;
//   - the camera's look step: the up-and-down part of the player's look
//     input taken out while the gaze aims;
//   - the viewport's input: the recenter key noted.
// Without a VR runtime none of them changes anything.

// What the hooks ask of the director.
struct GazeHost {
	// The player's viewport, or null.
	void* (*mainViewport)() = nullptr;
	// The recenter reference - its heading (radians) and place - and whether
	// there is one.
	bool (*reference)(float& yaw, Vec3& position) = nullptr;
	// The actor the player's view is rendered for (the player's figure), or
	// null; for the log only.
	void* (*viewActor)() = nullptr;
};

void InstallGazeHooks(const game::SiteTable& sites, const Settings& settings, const GazeHost& host);

// Whether the recenter key was pressed since this was last asked. The key is
// taken from the key events the game itself gets (core/KeyNames.h, KeyLatch).
bool TakeRecenter();

}  // namespace blvr::vr
