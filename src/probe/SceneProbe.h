#pragma once

#include "game/Sites.h"

namespace blvr::probe {

// Reconnaissance, switched on with [Debug] SceneProbe=1: detours the four
// camera scene constructors, changes nothing, and writes to the log who
// builds a camera scene, with what, how often a frame and on which thread.
// The first appearance of every caller is logged with its arguments; every
// few seconds a table of the calls per presented frame follows.
void InstallSceneProbe(const game::SiteTable& sites);

}  // namespace blvr::probe
