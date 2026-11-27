#pragma once

#include "core/Settings.h"
#include "game/Sites.h"

namespace blvr::probe {

// Reconnaissance: which of the game's code writes and reads four bytes of
// the player's camera, in what order within a tick. Switched on with
//   [Debug] WatchAtSecond=<seconds after the start>
//           WatchHolder=camera | actor | controller
//           WatchOffset=<hexadecimal offset in that object>
//           WatchTicks=<how many ticks, 3 by default>
// "camera" is the camera object (game/EngineLayout.h, kCameraActorObject),
// "actor" the camera's actor, "controller" the player's controller.
//
// It arms the processor's debug registers on the game's thread
// (probe/AccessLedger.h) and writes, when the ticks are over, a line to the
// log for every place that touched the field: the address after the
// instruction, write or read, how often, the field's value after the first
// and the last time, and the return addresses up the stack.
//
// Only the game's thread is watched: what another thread does to the field
// is not seen.
void InstallAccessWatch(const game::SiteTable& sites, const Settings& settings);

}  // namespace blvr::probe
