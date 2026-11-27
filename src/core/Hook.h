#pragma once

#include "core/Types.h"

namespace blvr::mem {

// Writes into the game's code and restores the page protection.
bool SafeWrite(UInt32 address, const void* data, UInt32 size);

// Detours a whole function at its entry. `expected` are the game's own bytes
// of the instructions the detour displaces (entryLength of them, whole
// instructions with nothing relative in them, at least five bytes).
//
// *original is set to what to call for the original function before the
// entry is written, so a thread that runs into the detour at once finds it.
// False when the site was left alone - then *original stays as it was and a
// line under `name` in the log says why. When another plugin's jump already
// stands at the entry the two are chained (core/EntryPlan.h), and *original
// leads into that plugin.
bool InstallEntryDetour(const char* name, UInt32 address, const UInt8* expected, UInt32 entryLength,
                        void* replacement, void** original);

// Replaces one slot of a virtual function table. *original is set to the
// slot's previous content before the slot is written. False when the write
// failed.
bool ReplaceVtableSlot(const char* name, UInt32 vtable, UInt32 index, void* replacement,
                       void** original);

}  // namespace blvr::mem
