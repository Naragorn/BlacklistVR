#pragma once

#include "core/Settings.h"
#include "game/Sites.h"

namespace blvr::probe {

// Reconnaissance: which of the game's code reads and writes up to four
// fields of the player's camera, controller or figure, and in which tick.
// Switched on with
//   [Debug] WatchAtSecond=<seconds after the start>
//           Watch=camera+1534,figure+AC      (holder + hexadecimal offset)
//           WatchTicks=<how many ticks, 3 by default>
// "camera" is the camera object (game/EngineLayout.h, kCameraActorObject),
// "actor" the camera's actor, "controller" the player's controller, "figure"
// the actor the player's view is rendered for.
//
// It arms the processor's debug registers on the game's thread
// (probe/AccessLedger.h) and writes, when the ticks are over, a line to the
// log for every place that touched a field: the address after the
// instruction, how often and how often it changed the field, the watch's
// ticks of its first and last time, the field's value after those, and the
// return addresses up the stack. A place first seen in the tick of an event -
// a shot - is that event's.
//
// Only the game's thread is watched: what another thread does to a field is
// not seen.
//
// figure: the actor the player's view is rendered for, or null.
void InstallAccessWatch(const game::SiteTable& sites, const Settings& settings, void* (*figure)());

}  // namespace blvr::probe
