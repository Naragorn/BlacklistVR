#pragma once

namespace blvr::platform {

// When the plugin's hooks go in.
//
// The loader loads every plugin of the scripts folder in one go, before the
// game's own code runs on, and each plugin looks for its places in the
// game's code as it is loaded. A plugin loaded before another must leave that
// code alone until the other has looked: the Fusion Fix finds functions by
// their first bytes, and one whose first bytes had become BlacklistVR's jump
// it did not find - MEASURED: the game ended six seconds after its start (run
// win-fusionfix-hub of 19:27; "BlacklistVR.asi" is loaded before
// "SplinterCellBlacklist.FusionFix.asi").
//
// So the plugin changes nothing of the game's code while it is loaded. It
// points a few slots of the game's import table - data, which nobody looks
// for code in - at thunks of its own (core/StartThunk.h); they are functions
// the game calls all the time from its first step on. The first call through
// one of them comes from the game's own code, after the loader is done: there
// `start` runs, once, and the slots get back what they held.
void AtGameStart(void (*start)());

// Runs the start now if it has not run: for a point that must not be passed
// without it.
void EnsureGameStarted();

// The same wait for something later: `step` runs once, at the next call the
// game's own code makes through one of the watched imports - that is, after
// whatever is running now, another plugin's code round it too, has returned
// to the game. Up to four may wait at a time; one more runs at once.
void AtNextGameStep(void (*step)());

}  // namespace blvr::platform
