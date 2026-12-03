#pragma once

#include "core/Settings.h"
#include "game/Sites.h"

namespace blvr::probe {

// Reconnaissance: which of the game's code reads and writes up to four
// fields of the player's camera, controller or figure, or of a place found by
// its numbers, and in which tick. Switched on with
//   [Debug] WatchAtSecond=<seconds after the start>
//           Watch=camera+1534,figure+AC      (holder + hexadecimal offset)
//           WatchTicks=<how many ticks, 3 by default>
//           WatchUntilSecond=<the second it ends at even with ticks left;
//                             0, the default: its ticks alone>
//           WatchFind=12,23                  (the numbers "found" stands for)
//           WatchFindThen=9,23               (what they are later, optional)
//           WatchFindThenSecond=<when they are that>
// "camera" is the camera object (game/EngineLayout.h, kCameraActorObject),
// "actor" the camera's actor, "controller" the player's controller, "figure"
// the actor the player's view is rendered for. "found" is the first place in
// the game's memory where the numbers of WatchFind stand one after the other
// (32-bit, on the four-byte grid), "found1" the second, up to "found63"
// (probe/ValueSearch.h): a count the game shows - the rounds in the gun -
// whose owner is not known yet. The search runs once, at WatchAtSecond, and
// holds the game's thread while it reads (half a second for 1 GB); the log
// lists every place it found. The same numbers stand in many places (30 for
// the pistol's 12 and 23): with WatchFindThen only the places that hold those
// numbers at WatchFindThenSecond stay - the count went down with the shots,
// the copies did not - and the watch arms then.
//
// When it is over, the log says for every field its value when armed and
// now: a field that changed without a hit was written by another thread, or
// the debug registers did not stop the thread.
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
