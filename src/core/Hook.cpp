#include "core/Hook.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/CodeWriter.h"
#include "core/EntryDetour.h"
#include "core/EntryPlan.h"
#include "core/Log.h"

namespace blvr::mem {
namespace {

constexpr UInt32 kTrampolineSize = 64;
constexpr UInt32 kMaxEntryLength = 32;

// The file a code address lies in, for the log line about a foreign jump.
const char* ModuleNameOf(UInt32 address, char* buffer, UInt32 capacity) {
	HMODULE module = nullptr;
	const DWORD flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
	                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
	if (GetModuleHandleExA(flags, reinterpret_cast<const char*>(address), &module) == 0 ||
	    module == nullptr || GetModuleFileNameA(module, buffer, capacity) == 0) {
		return "no loaded module";
	}
	return FileBaseName(buffer);
}

}  // namespace

bool SafeWrite(UInt32 address, const void* data, UInt32 size) {
	DWORD oldProtect = 0;
	auto* target = reinterpret_cast<UInt8*>(address);
	if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &oldProtect)) {
		return false;
	}
	const auto* source = static_cast<const UInt8*>(data);
	for (UInt32 i = 0; i < size; ++i) {
		target[i] = source[i];
	}
	DWORD ignored = 0;
	VirtualProtect(target, size, oldProtect, &ignored);
	FlushInstructionCache(GetCurrentProcess(), target, size);
	return true;
}

bool InstallEntryDetour(const char* name, UInt32 address, const UInt8* expected, UInt32 entryLength,
                        void* replacement, void** original) {
	if (address == 0 || entryLength < 5 || entryLength > kMaxEntryLength) {
		BLVR_LOG("Hook %s: not installed - no address or an entry length of %u", name, entryLength);
		return false;
	}
	const auto* current = reinterpret_cast<const UInt8*>(address);
	const EntryPlan plan = PlanEntry(current, address, expected, entryLength);
	if (plan.state == EntryState::Unknown) {
		BLVR_LOG("Hook %s: at %08X the bytes are %02X %02X %02X %02X %02X %02X %02X %02X - not the "
		         "game's own and no plugin's jump; left alone",
		         name, address, current[0], current[1], current[2], current[3], current[4],
		         current[5], current[6], current[7]);
		return false;
	}

	auto* trampoline = static_cast<UInt8*>(
		VirtualAlloc(nullptr, kTrampolineSize, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (trampoline == nullptr) {
		BLVR_LOG("Hook %s: no executable memory for the trampoline", name);
		return false;
	}
	const UInt32 trampolineAddress = reinterpret_cast<UInt32>(trampoline);

	UInt8 patch[kMaxEntryLength];
	UInt32 patchLength = 0;
	if (plan.state == EntryState::Pristine) {
		if (BuildEntryTrampoline(trampoline, kTrampolineSize, trampolineAddress, address, expected,
		                         entryLength) == 0) {
			BLVR_LOG("Hook %s: the trampoline could not be built", name);
			return false;
		}
		patchLength = BuildEntryPatch(patch, sizeof(patch), address, reinterpret_cast<UInt32>(replacement),
		                              entryLength);
	} else {
		// Chained behind another plugin's jump: the "original" is that jump's
		// target, and only its five bytes are replaced - what follows them is
		// that plugin's business.
		CodeWriter code(trampoline, kTrampolineSize, trampolineAddress);
		code.JumpRelative(plan.foreignTarget);
		patchLength = BuildEntryPatch(patch, sizeof(patch), address, reinterpret_cast<UInt32>(replacement), 5);
		char path[MAX_PATH];
		BLVR_LOG("Hook %s: a jump to %08X (%s) already stands at %08X - chained in front of it", name,
		         plan.foreignTarget, ModuleNameOf(plan.foreignTarget, path, sizeof(path)), address);
	}
	void* const previous = *original;
	*original = trampoline;
	if (patchLength == 0 || !SafeWrite(address, patch, patchLength)) {
		*original = previous;
		BLVR_LOG("Hook %s: the entry at %08X could not be written", name, address);
		return false;
	}
	BLVR_LOG("Hook %s: installed at %08X", name, address);
	return true;
}

bool InstallTap(const char* name, UInt32 address, const UInt8* expected, UInt32 siteLength,
                TapCallback callback) {
	if (address == 0 || siteLength < 5 || siteLength > kMaxEntryLength) {
		BLVR_LOG("Tap %s: not installed - no address or a site length of %u", name, siteLength);
		return false;
	}
	const auto* current = reinterpret_cast<const UInt8*>(address);
	EntryPlan plan;
	plan.state = EntryState::Pristine;
	if (expected != nullptr) {
		plan = PlanEntry(current, address, expected, siteLength);
	}
	if (plan.state == EntryState::Unknown) {
		BLVR_LOG("Tap %s: at %08X the bytes are %02X %02X %02X %02X %02X %02X - not the game's own; left alone",
		         name, address, current[0], current[1], current[2], current[3], current[4], current[5]);
		return false;
	}
	// Another plugin's jump stands at the site: the tap goes in front of it,
	// and only the jump's five bytes are replaced (core/TapStub.h).
	const bool chained = plan.state == EntryState::ForeignJump;
	if (chained) {
		siteLength = 5;
	}
	auto* stub = static_cast<UInt8*>(
		VirtualAlloc(nullptr, kTapStubMaxSize, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (stub == nullptr) {
		BLVR_LOG("Tap %s: no executable memory for the stub", name);
		return false;
	}
	UInt8 patch[kMaxEntryLength];
	const UInt32 built =
		chained ? BuildTapStubBefore(stub, kTapStubMaxSize, reinterpret_cast<UInt32>(stub), reinterpret_cast<UInt32>(callback),
		                             plan.foreignTarget)
		        : BuildTapStub(stub, kTapStubMaxSize, reinterpret_cast<UInt32>(stub), address, current, siteLength,
		                       reinterpret_cast<UInt32>(callback));
	if (chained) {
		char path[MAX_PATH];
		BLVR_LOG("Tap %s: a jump to %08X (%s) already stands at %08X - chained in front of it", name, plan.foreignTarget,
		         ModuleNameOf(plan.foreignTarget, path, sizeof(path)), address);
	}
	if (built == 0 ||
	    BuildEntryPatch(patch, sizeof(patch), address, reinterpret_cast<UInt32>(stub), siteLength) == 0 ||
	    !SafeWrite(address, patch, siteLength)) {
		BLVR_LOG("Tap %s: the site at %08X could not be written", name, address);
		return false;
	}
	BLVR_LOG("Tap %s: installed at %08X", name, address);
	return true;
}

bool ReplaceVtableSlot(const char* name, UInt32 vtable, UInt32 index, void* replacement,
                       void** original) {
	const UInt32 slot = vtable + index * 4;
	void* const before = *original;
	void* const previous = *reinterpret_cast<void**>(slot);
	*original = previous;
	if (!SafeWrite(slot, &replacement, sizeof(replacement))) {
		*original = before;
		BLVR_LOG("Hook %s: vtable slot %08X could not be written", name, slot);
		return false;
	}
	BLVR_LOG("Hook %s: vtable %08X slot %u (was %08X)", name, vtable, index,
	         reinterpret_cast<UInt32>(previous));
	return true;
}

}  // namespace blvr::mem
