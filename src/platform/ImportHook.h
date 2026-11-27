#pragma once

#include "core/Types.h"

namespace blvr::platform {

// The slot of the game executable's import table that holds `function` of
// `dll` (case-insensitive DLL name), or nullptr when the executable does not
// import it by name.
void** FindImportSlot(const char* dll, const char* function);

// Points an import of the game executable at `replacement`. *original is set
// to what the slot held before the slot is written. False when the import
// does not exist or could not be written; a line under `name` in the log
// says which.
bool ReplaceImport(const char* name, const char* dll, const char* function, void* replacement,
                   void** original);

}  // namespace blvr::platform
