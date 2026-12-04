// Cover taken by leaning on a wall (vr/LeanCover.h).

#include <cmath>
#include <cstdio>

#include "vr/LeanCover.h"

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

LeanInput Lean(float x, float y, UInt32 now, bool inCover = false, bool walking = false) {
	LeanInput in;
	in.known = true;
	in.leanX = x;
	in.leanY = y;
	in.inCover = inCover;
	in.walking = walking;
	in.nowMs = now;
	return in;
}

void Into() {
	std::printf("Into cover\n");
	LeanCover lean;
	LeanStep step = lean.Step(Lean(0.03f, 0.0f, 1000));
	Check(!step.probe && !step.press, "standing upright: nothing");
	step = lean.Step(Lean(-0.12f, 0.0f, 1100));
	Check(!step.probe, "a lean begun: not yet - held a moment first");
	step = lean.Step(Lean(-0.12f, 0.0f, 1400));
	Check(step.probe && step.dirX < -0.99f && std::fabs(step.dirY) < 0.01f, "held a quarter second: the game is asked for a wall that way");
	Check(!step.press, "but nothing pressed before the wall is found");
	lean.Probed(true, 1400);
	step = lean.Step(Lean(-0.12f, 0.0f, 1410));
	Check(step.press, "a wall: B pressed");
	step = lean.Step(Lean(-0.12f, 0.0f, 1600));
	Check(!step.press && !step.probe, "let go after a tenth of a second, and not asked again");

	LeanCover none;
	none.Step(Lean(0.0f, 0.15f, 0));
	step = none.Step(Lean(0.0f, 0.15f, 300));
	Check(step.probe, "asked");
	none.Probed(false, 300);
	step = none.Step(Lean(0.0f, 0.15f, 320));
	Check(!step.press, "no wall that way: nothing pressed");
	step = none.Step(Lean(0.0f, 0.15f, 900));
	Check(!step.probe, "and not asked again at once");
	step = none.Step(Lean(0.0f, 0.15f, 1400));
	Check(step.probe, "but again after a second");
}

void Refusals() {
	std::printf("Not into cover\n");
	LeanCover lean;
	lean.Step(Lean(-0.2f, 0.0f, 0, false, true));
	LeanStep step = lean.Step(Lean(-0.2f, 0.0f, 500, false, true));
	Check(!step.probe, "walking: the lean is the walk's, not a wall's");
	LeanInput unknown = Lean(-0.2f, 0.0f, 600);
	unknown.known = false;
	lean.Step(unknown);
	step = lean.Step(unknown);
	Check(!step.probe && !step.press, "the player's body not known: nothing");
}

void OutOf() {
	std::printf("Out of cover\n");
	LeanCover lean;
	lean.Step(Lean(-0.12f, 0.0f, 0));
	lean.Step(Lean(-0.12f, 0.0f, 300));
	lean.Probed(true, 300);
	lean.Step(Lean(-0.12f, 0.0f, 310));
	LeanStep step = lean.Step(Lean(-0.02f, 0.0f, 2000, true));
	Check(!step.press, "in cover, upright again: stays");
	step = lean.Step(Lean(0.10f, 0.0f, 2100, true));
	Check(!step.press, "leaning away from the wall: not yet");
	step = lean.Step(Lean(0.10f, 0.0f, 2450, true));
	Check(step.press, "held away from it: B pressed, out of cover");
	step = lean.Step(Lean(0.10f, 0.0f, 2600, false));
	Check(!step.press, "let go");
	step = lean.Step(Lean(-0.12f, 0.0f, 2700, false));
	Check(!step.probe, "a lean at once after: not before the pause is over");
}

}  // namespace

int main() {
	Into();
	Refusals();
	OutOf();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
