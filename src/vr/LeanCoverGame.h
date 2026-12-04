#pragma once

#include "core/Settings.h"
#include "game/Sites.h"

namespace blvr::vr {

// The game's side of vr/LeanCover.h: the player's lean from the runtime's
// body, the game's own cover probe (game/Sites.h, CoverSearch), and the
// cover button pressed. Without [VR] LeanCover nothing here is read or
// called.

void InstallLeanCover(const game::SiteTable& sites, const Settings& settings);

// Each tick, on the game's thread.
void UpdateLeanCover(const Settings& settings, bool follows, void* figure, void* viewport);

// Whether the cover button is to be down now (vr/HandInputGame.cpp adds it to
// the pad's keys).
bool LeanCoverPressing();

}  // namespace blvr::vr
