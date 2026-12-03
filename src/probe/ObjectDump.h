#pragma once

#include "core/Settings.h"
#include "game/Sites.h"

namespace blvr::probe {

// Reconnaissance: the memory of the player's controller, figure, camera
// actor and camera object, the weapon in the figure's hand and its
// inventory, written to BlacklistVR-dumps\object-<n>-<name>.bin
// at given times:
//   [Debug] ObjectDumpAtSecond=<seconds after the start>
//           ObjectDumpCount=<how many, 1 by default>
//           ObjectDumpEverySeconds=<seconds between them>
// tools/objscan.py looks through such dumps for a direction - which fields
// hold the camera's own heading, which the gaze - and lists what differs
// between two of them.
//
// figure: the actor the player's view is rendered for, or null.
void InstallObjectDump(const game::SiteTable& sites, const Settings& settings, void* (*figure)());

}  // namespace blvr::probe
