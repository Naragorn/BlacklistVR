#pragma once

#include "core/Settings.h"

namespace blvr::settings {

// The player's settings while the game runs (core/SettingsTable.h): served
// to a menu host or an editor through the plugin's export
// AsiSettings_GetApi (core/AsiSettings.h). A value set that way is checked,
// written to its line of BlacklistVR.ini - that line alone; the rest of the
// file, its comments too, stays as it is - and taken by the game's thread at
// its next tick.

// The settings read at the start become the ones served. Before this the
// export answers null.
void Serve(const Settings& loaded);

// On the game's thread: whether a setting changed since the last call. `out`
// then gets every setting that takes effect at once; one that needs a new
// start keeps the value the session began with.
bool TakeChange(Settings& out);

// Whether the recenter action was run since the last call.
bool TakeRecenterAsked();

// A setting changed by the plugin itself - a key of its own that switches
// something a menu shows too. The same way as a menu's change: checked,
// written to the file, told to whoever listens, taken at the next tick.
// False: not served, or the value was not taken.
bool SetByPlugin(const char* id, const char* value);

}  // namespace blvr::settings
