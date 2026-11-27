#pragma once

#include "core/Types.h"

namespace blvr::mem {

// Follows a chain of ebp frames: each frame holds the caller's frame pointer
// and, four bytes up, the address the function returns to. The game's
// functions keep such frames, so from the frame pointer a detour is entered
// with, the return addresses up to the main loop can be read - who called the
// caller, and who called that.
//
// Reads nothing outside [stackLow, stackHigh): a frame pointer that leaves
// the thread's stack, is not aligned, or does not lie above the frame before
// it ends the walk. Returns the number of return addresses written.
inline UInt32 WalkFrames(UInt32 framePointer, UInt32 stackLow, UInt32 stackHigh, UInt32* out,
                         UInt32 capacity) {
	UInt32 count = 0;
	UInt32 frame = framePointer;
	while (count < capacity) {
		if ((frame & 3) != 0 || frame < stackLow || stackHigh < 8 || frame > stackHigh - 8) {
			break;
		}
		const auto* slots = reinterpret_cast<const UInt32*>(frame);
		const UInt32 next = slots[0];
		const UInt32 returnAddress = slots[1];
		if (returnAddress == 0) {
			break;
		}
		out[count++] = returnAddress;
		if (next <= frame) {
			break;
		}
		frame = next;
	}
	return count;
}

}  // namespace blvr::mem

// The frame pointer the function that called the current function runs with.
// Only directly inside a detour or hook function, and only in a build that
// keeps frame pointers (/Oy-, set for the whole plugin): the current
// function's own "push ebp" then lies right under its return address.
#define BLVR_CALLER_FRAME() (*(reinterpret_cast<UInt32*>(_AddressOfReturnAddress()) - 1))
