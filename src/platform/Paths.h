#pragma once

#include "core/Types.h"

namespace blvr::platform {

// Remembers BlacklistVR's own module (from DllMain).
void SetPluginModule(void* module);

// The full path of a file beside BlacklistVR.asi (the game's scripts folder).
// False when the path does not fit.
bool PluginFilePath(const char* fileName, char* out, UInt32 capacity);

}  // namespace blvr::platform
