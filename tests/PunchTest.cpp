// A guard knocked out by a punch of the player's hand (vr/Punch.h).

#include <cstdio>

#include "vr/Punch.h"

using namespace blvr;
using namespace blvr::vr;
using game::Vector;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

void Struck() {
	std::printf("Who the punch strikes\n");
	// Two guards, their places at the middle of their bodies; a hundred
	// units to the metre.
	const Vector guards[2] = {{100, 0, 100}, {300, 0, 100}};
	const Vector hands[2] = {{70, 10, 160}, {0, 0, 0}};
	Check(StruckGuard(hands, 2, guards, 2, 100.0f) == 0, "a fist 0.3 m before the first's chest, at its head's height: the first");
	const Vector far[2] = {{200, 0, 160}, {0, 0, 0}};
	Check(StruckGuard(far, 2, guards, 2, 100.0f) == -1, "a metre from both: nobody");
	const Vector low[2] = {{100, 0, -10}, {0, 0, 0}};
	Check(StruckGuard(low, 2, guards, 2, 100.0f) == -1, "under its feet: nobody");
	const Vector high[2] = {{100, 0, 220}, {0, 0, 0}};
	Check(StruckGuard(high, 2, guards, 2, 100.0f) == -1, "above its head: nobody");
	const Vector second[2] = {{0, 0, 0}, {280, 20, 120}};
	Check(StruckGuard(second, 2, guards, 2, 100.0f) == 1, "the other hand at the second: the second");
	const Vector both[2] = {{140, 0, 140}, {260, 0, 140}};
	Check(StruckGuard(both, 2, guards, 2, 100.0f) == 0, "both near: the one nearer to a fist (a tie: the first)");
	Check(StruckGuard(hands, 2, guards, 0, 100.0f) == -1 && StruckGuard(hands, 0, guards, 2, 100.0f) == -1, "no guards, no hands: nobody");
	Check(kKnockOutDetails == 0x113, "the game's non-lethal, silent hand to hand (method 3, extras 0x11)");
	const FistReach reach = NearestToFist(far, 2, guards, 2);
	Check(reach.guard >= 0 && reach.across > 60.0f, "how near a fist came, for the log: a guard, and how far across");
	Check(NearestToFist(far, 2, guards, 0).guard == -1, "no guards: none");
}

}  // namespace

int main() {
	Struck();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
