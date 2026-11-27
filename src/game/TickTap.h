#pragma once

#include "game/Sites.h"

namespace blvr::game {

// One place for everything that has to happen at the start of a tick, on the
// game's thread, before the game's own logic and its camera update: the tap
// in the viewport's input update (Sites.h, InputUpdateKeys). A site takes
// one tap, so the tap is installed once and hands the tick to everyone who
// asked.
using TickCallback = void (*)(void* viewport);

// Adds a callback (up to four; more are refused with a log line) and installs
// the tap with the first. False when the tap could not be installed.
bool OnTickStart(const SiteTable& sites, TickCallback callback);

}  // namespace blvr::game
