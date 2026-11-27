#pragma once

#include "core/Types.h"

namespace blvr {

// BlacklistVR.ini beside BlacklistVR.asi. Every key has a default; a missing
// file is a file of defaults.
struct Settings {
	// [Debug]
	// Counts who builds camera scenes and logs it (probe/SceneProbe.h).
	bool sceneProbe = false;
};

// Reads the file once. Logs the path and every value that differs from its
// default.
void LoadSettings(Settings& out);

}  // namespace blvr
