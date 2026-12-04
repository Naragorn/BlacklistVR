#pragma once

#include "core/Settings.h"
#include "game/Sites.h"

namespace blvr::vr {

// The game's side of vr/DirectWalk.h: the tap between the figure's
// root-motion velocity and its physics (game/Sites.h, RootVelocity), and
// what the game's thread tells it each tick. Without [VR] DirectWalk nothing
// here is tapped or read.

void InstallDirectWalk(const game::SiteTable& sites, const Settings& settings);

// Each tick, on the game's thread. `follows`: the game's camera follows the
// figure. `figure`: the player's figure or null; `viewport`: the player's.
void UpdateDirectWalk(const Settings& settings, bool follows, void* figure, void* viewport);

}  // namespace blvr::vr
