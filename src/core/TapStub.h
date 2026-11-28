#pragma once

#include "core/Types.h"

namespace blvr::mem {

// A tap: code of BlacklistVR's run at a site inside the game's code, with the
// registers as they stand there, after which the game carries on as if nothing
// had happened. Used where a whole-function detour does not fit: in the middle
// of a function, or at an entry whose arguments are not known yet.
//
// The site's first instructions (five bytes or more, whole instructions with
// nothing relative in them) are replaced by a jump to a stub; the stub saves
// the flags, the eight general registers and the FPU/SSE state, calls the
// callback with a pointer to the saved registers, restores everything, runs
// the displaced instructions and jumps back behind them.
//
// What the callback gets. A change to a member is what the game continues
// with (the stub pops them back), except `esp`, which popad ignores.
struct TapContext {
	UInt32 edi, esi, ebp, esp, ebx, edx, ecx, eax;
	UInt32 eflags;

	// The stack pointer at the site: pushfd and pushad lie under it.
	UInt32 SiteStack() const { return reinterpret_cast<UInt32>(this) + sizeof(TapContext); }
	// A value on the site's stack; at a function's entry index 0 is the
	// return address and 1 the first stack argument.
	UInt32& Stack(UInt32 index) const { return reinterpret_cast<UInt32*>(SiteStack())[index]; }
};

static_assert(sizeof(TapContext) == 36, "pushad's eight registers and the flags");

using TapCallback = void(__cdecl*)(TapContext* context);

constexpr UInt32 kTapStubMaxSize = 96;

// Writes the stub. Returns its size, or 0 when the capacity is too small or
// siteLength is shorter than the five bytes the site's jump needs.
UInt32 BuildTapStub(UInt8* buffer, UInt32 capacity, UInt32 stubAddress, UInt32 siteAddress,
                    const UInt8* siteBytes, UInt32 siteLength, UInt32 callbackAddress);

// The same for a site where another plugin's jump already stands (the Fusion
// Fix hooks the middle of functions too): the callback runs first, and then
// the stub goes where that jump led - the other plugin's code, which runs the
// displaced instructions and returns behind them itself. Only the jump's five
// bytes of the site are replaced. Returns the stub's size, or 0 when the
// capacity is too small.
UInt32 BuildTapStubBefore(UInt8* buffer, UInt32 capacity, UInt32 stubAddress, UInt32 callbackAddress,
                          UInt32 foreignTarget);

}  // namespace blvr::mem
