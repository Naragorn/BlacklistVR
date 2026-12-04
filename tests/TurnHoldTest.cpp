// When the runtime's snap turn goes into the game's camera (vr/TurnHold.h).

#include <cstdio>

#include "vr/TurnHold.h"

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

constexpr SInt32 kSnap = 8192;

void Figure() {
	std::printf("The figure's own camera\n");
	TurnHold hold;
	SInt32 apply = 0, dropped = 0;
	Check(hold.Step(0, true, kCameraKindFigure, -1, apply, dropped) == TurnStep::None && apply == 0, "no turn: nothing");
	Check(hold.Step(kSnap, true, kCameraKindFigure, -1, apply, dropped) == TurnStep::Apply && apply == kSnap, "a turn goes in at once");
	Check(hold.Step(0, true, kCameraKindFigure, -1, apply, dropped) == TurnStep::None && apply == 0, "and only once");
}

void Blend() {
	std::printf("A blend towards the figure's camera (the rest after the entry, between walking and aiming)\n");
	TurnHold hold;
	SInt32 apply = 0, dropped = 0;
	// MEASURED: the rest after the mission's entry, a turn each half second.
	Check(hold.Step(-kSnap, true, kCameraKindBlend, kCameraKindFigure, apply, dropped) == TurnStep::EndBlend && apply == 0,
	      "the turn waits, the blend is ended");
	Check(hold.Step(0, true, kCameraKindFigure, -1, apply, dropped) == TurnStep::Apply && apply == -kSnap,
	      "the next tick's camera is the figure's: the turn goes in");
	Check(hold.Step(kSnap, true, kCameraKindBlend, kCameraKindFigure, apply, dropped) == TurnStep::EndBlend, "another waits");
	Check(hold.Step(kSnap, true, kCameraKindBlend, kCameraKindFigure, apply, dropped) == TurnStep::EndBlend,
	      "a second turn asked meanwhile waits with it");
	Check(hold.Step(0, true, kCameraKindFigure, -1, apply, dropped) == TurnStep::Apply && apply == 2 * kSnap, "both go in together");

	std::printf("A blend that does not end\n");
	hold.Forget();
	TurnStep step = hold.Step(kSnap, true, kCameraKindBlend, kCameraKindFigure, apply, dropped);
	for (UInt32 i = 1; i < kTurnWaitTicks; ++i) {
		step = hold.Step(0, true, kCameraKindBlend, kCameraKindFigure, apply, dropped);
	}
	Check(step == TurnStep::EndBlend, "it is told to end for as many ticks as a turn waits");
	Check(hold.Step(0, true, kCameraKindBlend, kCameraKindFigure, apply, dropped) == TurnStep::DropWaited && dropped == kSnap,
	      "then the turn is given up, and the log can say why");
	Check(hold.Step(0, true, kCameraKindFigure, -1, apply, dropped) == TurnStep::None && apply == 0, "nothing of it comes later");
}

void Blocked() {
	std::printf("Cameras the figure does not turn\n");
	TurnHold hold;
	SInt32 apply = 0, dropped = 0;
	Check(hold.Step(kSnap, true, kCameraKindBlend, 8, apply, dropped) == TurnStep::DropBlocked && dropped == kSnap,
	      "a blend towards a film: dropped, the blend left alone");
	Check(hold.Step(kSnap, true, kCameraKindBlend, -1, apply, dropped) == TurnStep::DropBlocked, "a blend whose next state is not known: dropped");
	Check(hold.Step(kSnap, true, 8, -1, apply, dropped) == TurnStep::DropBlocked, "a film: dropped");
	Check(hold.Step(kSnap, true, 3, -1, apply, dropped) == TurnStep::DropBlocked, "a menu: dropped");
	Check(hold.Step(kSnap, false, kCameraKindFigure, -1, apply, dropped) == TurnStep::DropBlocked && apply == 0,
	      "no state to read: dropped, never applied blind");
	Check(hold.Step(0, true, kCameraKindFigure, -1, apply, dropped) == TurnStep::None && apply == 0, "a dropped turn does not come back");
}

}  // namespace

int main() {
	Figure();
	Blend();
	Blocked();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
