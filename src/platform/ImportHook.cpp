#include "platform/ImportHook.h"

#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"

namespace blvr::platform {

void** FindImportSlot(const char* dll, const char* function) {
	const auto base = reinterpret_cast<UInt32>(GetModuleHandleA(nullptr));
	const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
	const IMAGE_DATA_DIRECTORY& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (directory.VirtualAddress == 0) {
		return nullptr;
	}
	const auto* descriptor = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
	for (; descriptor->Name != 0; ++descriptor) {
		if (_stricmp(reinterpret_cast<const char*>(base + descriptor->Name), dll) != 0) {
			continue;
		}
		// The name table tells which slot is which function; an executable
		// bound without one (OriginalFirstThunk 0) cannot be read by name.
		if (descriptor->OriginalFirstThunk == 0) {
			return nullptr;
		}
		const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA32*>(base + descriptor->OriginalFirstThunk);
		auto* slots = reinterpret_cast<void**>(base + descriptor->FirstThunk);
		for (UInt32 i = 0; names[i].u1.AddressOfData != 0; ++i) {
			if ((names[i].u1.Ordinal & IMAGE_ORDINAL_FLAG32) != 0) {
				continue;
			}
			const auto* byName = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData);
			if (std::strcmp(reinterpret_cast<const char*>(byName->Name), function) == 0) {
				return &slots[i];
			}
		}
	}
	return nullptr;
}

bool ReplaceImport(const char* name, const char* dll, const char* function, void* replacement,
                   void** original) {
	void** slot = FindImportSlot(dll, function);
	if (slot == nullptr) {
		BLVR_LOG("Import %s: the game does not import %s!%s", name, dll, function);
		return false;
	}
	void* const before = *original;
	void* const previous = *slot;
	*original = previous;
	if (!mem::SafeWrite(reinterpret_cast<UInt32>(slot), &replacement, sizeof(replacement))) {
		*original = before;
		BLVR_LOG("Import %s: the slot of %s!%s could not be written", name, dll, function);
		return false;
	}
	BLVR_LOG("Import %s: %s!%s redirected (was %08X)", name, dll, function, reinterpret_cast<UInt32>(previous));
	return true;
}

}  // namespace blvr::platform
