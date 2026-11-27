// Checks the ebp frame walk (core/StackWalk.h) on a made-up stack.

#include <cstdio>

#include "core/StackWalk.h"

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

using blvr::mem::WalkFrames;

UInt32 g_stack[32];

UInt32 At(UInt32 index) { return reinterpret_cast<UInt32>(&g_stack[index]); }

// Three frames: at slot 2 (returns to 0x401000), slot 8 (0x402000) and
// slot 20 (0x403000); the last frame's saved pointer is 0.
void BuildStack() {
	for (UInt32& slot : g_stack) slot = 0xDEADBEEF;
	g_stack[2] = At(8);
	g_stack[3] = 0x401000;
	g_stack[8] = At(20);
	g_stack[9] = 0x402000;
	g_stack[20] = 0;
	g_stack[21] = 0x403000;
}

void TestWalk() {
	std::printf("Walk\n");
	BuildStack();
	UInt32 out[8] = {};
	const UInt32 low = At(0);
	const UInt32 high = At(32);

	UInt32 count = WalkFrames(At(2), low, high, out, 8);
	Check(count == 3 && out[0] == 0x401000 && out[1] == 0x402000 && out[2] == 0x403000,
	      "three frames up to the one whose saved pointer ends the chain");

	count = WalkFrames(At(2), low, high, out, 2);
	Check(count == 2 && out[1] == 0x402000, "stops at the capacity");

	Check(WalkFrames(At(8), low, high, out, 8) == 2, "a walk can start further up");
	Check(WalkFrames(0, low, high, out, 8) == 0, "a null frame pointer");
	Check(WalkFrames(At(2) + 1, low, high, out, 8) == 0, "an unaligned frame pointer");
	Check(WalkFrames(low - 4, low, high, out, 8) == 0, "a frame below the stack");
	Check(WalkFrames(high - 4, low, high, out, 8) == 0, "a frame whose return address would lie past the stack");
	Check(WalkFrames(high - 8, low, high, out, 8) == 1, "the last frame that fits is read");
	Check(WalkFrames(At(2), 0, 4, out, 8) == 0, "a stack too small for a frame");
}

void TestBrokenChains() {
	std::printf("Broken chains\n");
	UInt32 out[8] = {};
	const UInt32 low = At(0);
	const UInt32 high = At(32);

	BuildStack();
	g_stack[8] = At(2);  // points back down: a loop
	Check(WalkFrames(At(2), low, high, out, 8) == 2, "a frame pointing back down ends the walk after it");

	BuildStack();
	g_stack[8] = At(8);  // points at itself
	Check(WalkFrames(At(2), low, high, out, 8) == 2, "a frame pointing at itself ends the walk");

	BuildStack();
	g_stack[8] = 0x7FFF0000;  // leaves the stack
	Check(WalkFrames(At(2), low, high, out, 8) == 2, "a frame pointer that leaves the stack ends the walk");

	BuildStack();
	g_stack[9] = 0;  // no return address
	Check(WalkFrames(At(2), low, high, out, 8) == 1, "a frame without a return address is not reported");
}

}  // namespace

int main() {
	TestWalk();
	TestBrokenChains();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
