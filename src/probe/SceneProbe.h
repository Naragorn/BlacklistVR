#pragma once

#include "game/GameImage.h"
#include "game/Sites.h"

namespace blvr::probe {

// Reconnaissance, switched on with [Debug] SceneProbe=1: detours the four
// camera scene constructors, changes nothing, and writes to the log who
// builds a camera scene, with what, how often a frame and on which thread.
// The first appearance of every caller is logged with its arguments; every
// few seconds a table of the calls per presented frame follows.
//
// tapeFrames != 0: once the plugin has run for tapeAtSecond seconds, that many
// frames are recorded event by event - scene constructors, the renderer's
// view steps, presents - and written to the log in order.
// The tape also lists every command object the renderer runs, by class.
void InstallSceneProbe(const game::GameImage& image, const game::SiteTable& sites, UInt32 tapeFrames,
                       UInt32 tapeAtSecond);

}  // namespace blvr::probe
