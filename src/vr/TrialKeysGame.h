#pragma once

#include "core/Settings.h"
#include "core/Types.h"

namespace blvr::vr {

// The game's side of vr/TrialKeys.h: the keys of [Debug] TrialKeys heard in
// the game's own key events, and each press turning its switch over through
// the plugin's settings (core/SettingsApi.h) - as the first person key does,
// so the value is one everywhere and every part goes by it from the next
// tick. Without the setting nothing here does anything.

void InstallTrialKeys(const Settings& settings);

// Each key event the game takes (vr/GazeHooks.cpp).
void NoteTrialKey(int key, int action);

// Each tick, on the game's thread: the keys pressed since, turned into their
// switches' changes.
void UpdateTrialKeys(const Settings& settings);

// Whether a key of the setting turns the switch `id` over: a part that
// would do nothing without its switch is to be made ready all the same.
bool TrialKeyFor(const Settings& settings, const char* id);

}  // namespace blvr::vr
