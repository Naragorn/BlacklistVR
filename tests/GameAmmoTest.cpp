// Checks what the runtime is told of the game's ammunition (vr/GameAmmo.h).

#include <cstdio>

#include "vr/GameAmmo.h"

namespace {

using namespace blvr;
using namespace blvr::vr;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

bool Is(const AmmoCounts& counts, UInt32 clip, UInt32 reserve, UInt32 capacity) {
	return counts.clip == clip && counts.reserve == reserve && counts.capacity == capacity;
}

void TestCounts() {
	std::printf("A gun's counts\n");
	Check(Is(AmmoToTell(true, 12, 23, 12), 12, 23, 12), "a full magazine and 23 in reserve (the pistol at the mission's start)");
	Check(Is(AmmoToTell(true, 0, 0, 12), 0, 0, 12), "nothing left at all is a count too");
	Check(Is(AmmoToTell(true, 13, 0, 12), 13, 0, 12), "a full magazine and one in the chamber");
	Check(Is(AmmoToTell(true, 1, 9999, 200), 1, 9999, 200), "the largest magazine and reserve taken");
}

void TestNotKnown() {
	std::printf("What is no gun's counts: not known now\n");
	Check(Is(AmmoToTell(false, 12, 23, 12), 0, 0, 0), "nothing read");
	Check(Is(AmmoToTell(true, 12, 23, 0), 0, 0, 0) && Is(AmmoToTell(true, 0, 0, -1), 0, 0, 0), "no magazine");
	Check(Is(AmmoToTell(true, 12, 23, 201), 0, 0, 0), "a magazine larger than any gun's");
	Check(Is(AmmoToTell(true, 14, 23, 12), 0, 0, 0), "more in the gun than a magazine and a chamber hold");
	Check(Is(AmmoToTell(true, -1, 23, 12), 0, 0, 0) && Is(AmmoToTell(true, 12, -1, 12), 0, 0, 0), "a negative count");
	Check(Is(AmmoToTell(true, 12, 10000, 12), 0, 0, 0), "a reserve beyond any");
}

}  // namespace

int main() {
	TestCounts();
	TestNotKnown();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
