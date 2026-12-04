#pragma once

#include "core/Settings.h"
#include "game/Sites.h"

namespace blvr::vr {

// The game's side of vr/Punch.h: the guards near the player's figure, the
// runtime's fists in the engine's space, and the game's own knock-out call.
// Without [VR] PunchKnockOut nothing here is read or called.

void InstallPunch(const game::SiteTable& sites, const Settings& settings);

// On the game's thread, when the runtime counts a strike: knocks out a guard
// a fist is at; true if one was (then the game's takedown button is not
// pressed for this strike). `figure`: the player's.
bool PunchKnockOut(void* figure);

bool PunchWanted();

}  // namespace blvr::vr
