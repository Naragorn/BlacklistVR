// Checks the bytes of the thunk that runs the plugin's start at the game's
// first step (core/StartThunk.h).

#include <cstdio>

#include "core/StartThunk.h"

namespace {

using namespace blvr;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

UInt32 U32(const UInt8* at) { return at[0] | (at[1] << 8) | (at[2] << 16) | (static_cast<UInt32>(at[3]) << 24); }

}  // namespace

int main() {
	std::printf("The start thunk\n");
	UInt8 bytes[mem::kStartThunkSize + 1];
	for (UInt8& b : bytes) b = 0xEE;
	mem::BuildStartThunk(bytes, 0x10000000, 0x10002000, 0x20003000);
	Check(bytes[0] == 0x9C && bytes[1] == 0x60, "the flags and every register are kept first");
	Check(bytes[2] == 0xE8 && U32(bytes + 3) == 0x2000 - 7, "then the call, relative to the instruction after it");
	Check(bytes[7] == 0x61 && bytes[8] == 0x9D, "the registers and the flags come back, in turn");
	Check(bytes[9] == 0xFF && bytes[10] == 0x25 && U32(bytes + 11) == 0x20003000, "and it goes on through the pointer kept for it");
	Check(bytes[mem::kStartThunkSize] == 0xEE, "fifteen bytes, none past them");
	mem::BuildStartThunk(bytes, 0x10002000, 0x10000000, 0x20003000);
	Check(U32(bytes + 3) == 0xFFFFDFF9u, "a call backwards wraps as two's complement does");
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
