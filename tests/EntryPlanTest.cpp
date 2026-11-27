// Checks the decision made at a function entry before it is detoured
// (core/EntryPlan.h): the game's own bytes, another plugin's jump, or neither.

#include <cstdio>

#include "core/EntryPlan.h"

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

using namespace blvr::mem;

// The first two instructions of the game's camera scene constructors:
//   push ebp; mov ebp, esp       55 8B EC
//   push -1                      6A FF
const UInt8 kExpected[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};
constexpr UInt32 kAddress = 0x005ACB60;

void TestPlan() {
	std::printf("Entry plan\n");

	const UInt8 own[8] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x11, 0x22};
	EntryPlan plan = PlanEntry(own, kAddress, kExpected, 5);
	Check(plan.state == EntryState::Pristine && plan.foreignTarget == 0, "the game's own bytes: pristine");

	// jmp rel32 to 0x10000000: rel = 0x10000000 - (0x005ACB60 + 5) = 0x0FA5349B
	const UInt8 jump[8] = {0xE9, 0x9B, 0x34, 0xA5, 0x0F, 0x68, 0x11, 0x22};
	plan = PlanEntry(jump, kAddress, kExpected, 5);
	Check(plan.state == EntryState::ForeignJump, "another plugin's jump is recognised");
	Check(plan.foreignTarget == 0x10000000, "and its target decoded");

	// call rel32 at an entry is no detour anyone plants; not chained.
	const UInt8 call[8] = {0xE8, 0x9B, 0x34, 0xA5, 0x0F, 0x68, 0x11, 0x22};
	plan = PlanEntry(call, kAddress, kExpected, 5);
	Check(plan.state == EntryState::Unknown, "a call at the entry is not chained");

	const UInt8 other[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x11, 0x22};
	plan = PlanEntry(other, kAddress, kExpected, 5);
	Check(plan.state == EntryState::Unknown && plan.foreignTarget == 0, "other bytes: unknown, nothing decoded");

	// A jump back over the address space's end wraps as the processor does.
	const UInt8 wrap[8] = {0xE9, 0xFB, 0xFF, 0xFF, 0xFF, 0, 0, 0};  // rel = -5: jumps to itself
	plan = PlanEntry(wrap, kAddress, kExpected, 5);
	Check(plan.state == EntryState::ForeignJump && plan.foreignTarget == kAddress, "a negative distance wraps");
}

}  // namespace

int main() {
	TestPlan();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
