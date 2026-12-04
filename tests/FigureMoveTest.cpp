// What the figure is doing, by its state's class (vr/FigureMove.h).

#include <cstdio>

#include "vr/FigureMove.h"

using namespace blvr::vr;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

void Kinds() {
	std::printf("The moves by their state's class\n");
	Check(MoveOfClass(".?AVUMovementState@@") == Move::Moving, "walking: UMovementState");
	Check(MoveOfClass(".?AVUCoverNavState@@") == Move::Cover && MoveOfClass(".?AVUCoverToCoverMkIIState@@") == Move::Cover &&
	          MoveOfClass(".?AVUFastExitFromCoverState@@") == Move::Cover && MoveOfClass(".?AVUExitBackAgainstWallState@@") == Move::Cover,
	      "cover: UCover..., its exits");
	Check(MoveOfClass(".?AVUHandToHandBaseState@@") == Move::HandToHand && MoveOfClass(".?AVUStealthKillState@@") == Move::HandToHand &&
	          MoveOfClass(".?AVUPostStealthKillState@@") == Move::HandToHand &&
	          MoveOfClass(".?AVUHandToHandCoverAdjustmentState@@") == Move::HandToHand,
	      "hand to hand: UHandToHand..., the stealth kill and after it, from cover too");
	Check(MoveOfClass(".?AVUGeoDeathFromAboveState@@") == Move::HandToHand && MoveOfClass(".?AVUDeathFromAboveBaseState@@") == Move::HandToHand &&
	          MoveOfClass(".?AVUGeoHandToHandBreakWindowState@@") == Move::HandToHand &&
	          MoveOfClass(".?AVUGeoHoistAttackState@@") == Move::HandToHand && MoveOfClass(".?AVURappelKillState@@") == Move::HandToHand,
	      "hand to hand from a ledge, from above, from a rope: before the climbing they start like");
	Check(MoveOfClass(".?AVUGeoLedgeNavState@@") == Move::Climbing && MoveOfClass(".?AVUHoistFromLedgeState@@") == Move::Climbing &&
	          MoveOfClass(".?AVUDropToLadderState@@") == Move::Climbing && MoveOfClass(".?AVUJumpToLedgeState@@") == Move::Climbing &&
	          MoveOfClass(".?AVUClimbOverRailingState@@") == Move::Climbing && MoveOfClass(".?AVUMovementToGeoState@@") == Move::Climbing,
	      "climbing: ledges, pipes, ladders, the jumps and drops to and from them");
	Check(MoveOfClass(".?AVUMarkExecutionState@@") == Move::MarkExecute && MoveOfClass(".?AVUMarkAndExecReloadState@@") == Move::MarkExecute &&
	          MoveOfClass(".?AVUHumanShieldMarkExecutionState@@") == Move::MarkExecute,
	      "mark and execute");
	Check(MoveOfClass(".?AVUUseDoorState@@") == Move::Other && MoveOfClass(".?AVUMovement@@") == Move::Other, "anything else: other");
}

void Refusals() {
	std::printf("No class, or not a state\n");
	Check(MoveOfClass(nullptr) == Move::None, "no class: none");
	Check(MoveOfClass("") == Move::None && MoveOfClass(".?AV") == Move::None, "an empty name: none");
	Check(MoveOfClass("UCoverNavState") == Move::None, "a name not decorated: none");
}

void Words() {
	std::printf("The moves' words for the log\n");
	Check(MoveWord(Move::Cover)[0] == 'c' && MoveWord(Move::HandToHand)[0] == 'h' && MoveWord(Move::Climbing)[0] == 'c' &&
	          MoveWord(Move::None)[0] == 'n',
	      "each has one");
}

}  // namespace

int main() {
	Kinds();
	Refusals();
	Words();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
