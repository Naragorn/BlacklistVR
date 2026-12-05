// Keys that turn a trial's switch over in a run (vr/TrialKeys.h).

#include <cstdio>
#include <cstring>

#include "vr/TrialKeys.h"

using namespace blvr;
using namespace blvr::vr;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

void Usable() {
	std::printf("Which switches a key can turn over\n");
	Check(TrialSwitchUsable("VR.FigureBody") && TrialSwitchUsable("VR.FigureTorso") && TrialSwitchUsable("VR.DirectWalk") &&
	          TrialSwitchUsable("VR.TakedownOwnBody"),
	      "the trials of first person: live switches of the table");
	Check(TrialSwitchUsable("vr.figuretorso"), "an id without regard to case");
	Check(!TrialSwitchUsable("VR.Enabled"), "a switch that shows only at the next start: not");
	Check(!TrialSwitchUsable("VR.RenderScale"), "a number: not");
	Check(!TrialSwitchUsable("VR.LeanCover"), "a switch not in the table: not");
	Check(!TrialSwitchUsable("") && !TrialSwitchUsable(nullptr), "nothing: not");
}

void Parsed() {
	std::printf("The pairs of the setting\n");
	TrialKey keys[kMostTrialKeys];
	UInt32 skipped = 99;
	UInt32 count = ParseTrialKeys("F5:VR.FigureTorso,F6:VR.FigureBody,F7:VR.DirectWalk", keys, kMostTrialKeys, &skipped);
	Check(count == 3 && skipped == 0, "three pairs, none left out");
	Check(keys[0].key == 0x74 && std::strcmp(keys[0].id, "VR.FigureTorso") == 0, "F5 turns the torso over");
	Check(keys[2].key == 0x76 && std::strcmp(keys[2].id, "VR.DirectWalk") == 0, "F7 the walk");
	Check(TrialKeyTurns(keys, count, "VR.FigureBody") && TrialKeyTurns(keys, count, "vr.directwalk"), "which settings the keys turn");
	Check(!TrialKeyTurns(keys, count, "VR.TakedownOwnBody"), "and which they do not");

	count = ParseTrialKeys("", keys, kMostTrialKeys, &skipped);
	Check(count == 0 && skipped == 0, "empty: none");
	count = ParseTrialKeys(nullptr, keys, kMostTrialKeys, &skipped);
	Check(count == 0 && skipped == 0, "no text: none");

	count = ParseTrialKeys("Nope:VR.FigureBody,F4:VR.Enabled,F5,F6:,:VR.FigureBody,F4:VR.TakedownOwnBody", keys, kMostTrialKeys, &skipped);
	Check(count == 1 && skipped == 5 && keys[0].key == 0x73, "an unknown key, a switch not live, no id, no key: left out, the good one kept");

	count = ParseTrialKeys("F4:VR.TakedownOwnBody,,F5:VR.FigureTorso", keys, kMostTrialKeys, &skipped);
	Check(count == 2 && skipped == 0, "an empty part between two commas is no pair and no fault");

	count = ParseTrialKeys("F5:VR.FigureTorsoAndAVeryLongNameIndeed", keys, kMostTrialKeys, &skipped);
	Check(count == 0 && skipped == 1, "an id too long for the pair: left out");

	count = ParseTrialKeys("F5:VR.FigureTorso,F6:VR.FigureBody", keys, 1, &skipped);
	Check(count == 1 && skipped == 1, "more pairs than room: the rest left out");
}

}  // namespace

int main() {
	Usable();
	Parsed();
	std::printf(g_failed == 0 ? "all passed\n" : "%d FAILED\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
