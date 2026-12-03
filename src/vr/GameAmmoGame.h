#pragma once

#include "game/GameImage.h"
#include "game/Sites.h"
#include "vr/GameAmmo.h"

namespace blvr::vr {

// The game's ammunition for the gun of the framework's runtime (vr/GameAmmo.h
// has the decisions): the counts of the weapon in the player's hand, and the
// rounds a full magazine holds, asked of the game (game/Sites.h, ClipSize).
// Only with that runtime (vr/HandInputGame.cpp asks): without it nothing here
// reads or calls anything.

void InstallGameAmmo(const game::GameImage& image, const game::SiteTable& sites);

// At the tick's start, on the game's thread. `figure`: the player's figure or
// null. "Not known now" (a capacity of 0) where nothing is read or the clip
// size is not found. The log says what is read whenever it changes (the first
// few dozen times).
AmmoCounts GameAmmoNow(void* figure);

}  // namespace blvr::vr
