#pragma once

#include "core/Settings.h"
#include "core/Types.h"
#include "vr/EyeProjection.h"

namespace blvr::vr {

// The evidence dumps: what the player is shown, written as bitmaps into
// BlacklistVR-dumps beside the plugin - both eyes' pictures (each eye's own
// rectangle), or the screen in the room's picture while that is shown, and
// the interface's layer with its alpha where there is one.

// What is shown now.
struct DumpView {
	UInt32 tick = 0;
	bool screen = false;          // the screen in the room is shown (vr/FlatScreen.h)
	float stageAspect = 16.0f / 9.0f;
	bool hasPicture[2] = {false, false};
	EyeBounds bounds[2];          // each eye's rectangle of its picture
	bool layer = false;           // the interface's layer is shown (vr/HudLayer.h)
};

// Makes the dumps that are due: those asked for by time ([Debug]
// EyeDumpAtSecond, EyeDumpEverySeconds, EyeDumpCount; elapsedMs since the
// plugin's start), and a short row of them after the key of [Debug]
// EyeDumpOnKey (dumpKey: it was pressed since the last call) - a shot's first
// third of a second.
void MakeDueDumps(const Settings& settings, UInt32 elapsedMs, bool dumpKey, const DumpView& view);

}  // namespace blvr::vr
