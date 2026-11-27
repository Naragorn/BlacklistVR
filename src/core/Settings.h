#pragma once

#include "core/Types.h"

namespace blvr {

// BlacklistVR.ini beside BlacklistVR.asi. Every key has a default; a missing
// file is a file of defaults.
struct Settings {
	// [Debug]
	// Counts who builds camera scenes and logs it (probe/SceneProbe.h).
	bool sceneProbe = false;
	// With the probe: record this many frames in order (probe/FrameTape.h)
	// once the plugin has run for TapeAtSecond seconds. 0 frames: no tape.
	UInt32 tapeFrames = 0;
	UInt32 tapeAtSecond = 90;
};

// Reads the file once. Logs the path and every value that differs from its
// default.
void LoadSettings(Settings& out);

}  // namespace blvr
