#pragma once

#include "core/Types.h"

namespace blvr::mem {

// A thunk for a slot of the game's import table that calls a function of the
// plugin's before it goes on to what the slot held (platform/GameStart.h).
// It fits any imported function: every register and the flags are as they
// were when it goes on, and the stack is the caller's.
//
//   pushfd
//   pushad
//   call fire              ; void __cdecl fire()
//   popad
//   popfd
//   jmp dword ptr [original]
//
// Pure byte work; tests/StartThunkTest.cpp.

constexpr UInt32 kStartThunkSize = 15;

// `thunkAddress`: where the bytes will lie. `originalAt`: the address of the
// pointer the thunk goes on to - read at every call, so it may be filled in
// after the thunk is written.
inline void BuildStartThunk(UInt8* out, UInt32 thunkAddress, UInt32 fireAddress, UInt32 originalAt) {
	const auto put = [](UInt8* at, UInt32 value) {
		at[0] = static_cast<UInt8>(value);
		at[1] = static_cast<UInt8>(value >> 8);
		at[2] = static_cast<UInt8>(value >> 16);
		at[3] = static_cast<UInt8>(value >> 24);
	};
	out[0] = 0x9C;  // pushfd
	out[1] = 0x60;  // pushad
	out[2] = 0xE8;  // call rel32, from the instruction after it
	put(out + 3, fireAddress - (thunkAddress + 7));
	out[7] = 0x61;  // popad
	out[8] = 0x9D;  // popfd
	out[9] = 0xFF;  // jmp dword ptr [abs32]
	out[10] = 0x25;
	put(out + 11, originalAt);
}

}  // namespace blvr::mem
