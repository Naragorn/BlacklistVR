#pragma once

#include <cstring>

namespace blvr::vr {

// What the figure is doing - walking, in cover, hand to hand, climbing - by
// the class of its current state. Pure; the caller is vr/FigureMoveGame.cpp.
//
// The player's pawn runs three state machines (game/EngineLayout.h,
// kPawnStateMachines); each one's current state is an object of a class
// derived from UEPLPlayerState (READ, 2026-12-04: the RTTI class hierarchy
// of the DirectX 11 executable, 315 such classes). The game itself tells
// cover by its states' names (READ: 0x015385E3 compares layer 0's state with
// Movement, CoverNav and CoverShoot). Here the class name from the RTTI is
// enough: the families below are the classes' own prefixes (READ, the list
// of the 315). Which of them the game really passes through is MEASURED
// only as far as docs/status.md says.

enum class Move { None, Moving, Cover, HandToHand, Climbing, MarkExecute, Other };

namespace detail {

inline bool StartsWith(const char* name, const char* prefix) { return std::strncmp(name, prefix, std::strlen(prefix)) == 0; }

inline bool AnyPrefix(const char* name, const char* const* prefixes) {
	for (; *prefixes != nullptr; ++prefixes) {
		if (StartsWith(name, *prefixes)) {
			return true;
		}
	}
	return false;
}

}  // namespace detail

// `decorated`: the class's name as the RTTI gives it (".?AVUCoverNavState@@",
// game/Rtti.h). Hand to hand is asked before climbing and cover: a kill from
// a ledge, from above or a rope, and the adjustment in cover, are UGeo...,
// U...DeathFromAbove, UHandToHandCover... .
inline Move MoveOfClass(const char* decorated) {
	if (decorated == nullptr || !detail::StartsWith(decorated, ".?AVU") || decorated[5] == '\0') {
		return Move::None;
	}
	const char* name = decorated + 4;
	static const char* const handToHand[] = {"UHandToHand", "UStealthKill", "UPostStealthKill", "UDeathFromAbove", "UGeoDeathFromAbove",
	                                         "UStopOnGapDeathFromAbove", "UGeoHandToHand", "UGeoHoistAttack", "UGeoAttack", "UHPipeAttack",
	                                         "UAttackFromLedge", "URappelKill", nullptr};
	static const char* const markExecute[] = {"UMarkExecution", "UMarkAndExec", "UMarkTarget", "UMultiMarkTarget", "UBeginMarkTarget",
	                                          "UHumanShieldMarkExecution", "URiotShieldMarkExecution", nullptr};
	static const char* const cover[] = {"UCover", "UFastExitFromCover", "UFastExitFromCorner", "UExitBackAgainstWall", nullptr};
	static const char* const climbing[] = {"UGeo", "UHoistFrom", "UDropFrom", "UDropTo", "UJumpTo", "UJumpOff", "UJumpOver", "UClimbOver",
	                                       "ULedgeToRappel", "URappelToLedge", "UMovementToGeo", "UFastRope", "USwitchToOppositeLedge",
	                                       "UShimmyToThroughWindow", nullptr};
	if (detail::AnyPrefix(name, handToHand)) {
		return Move::HandToHand;
	}
	if (detail::AnyPrefix(name, markExecute)) {
		return Move::MarkExecute;
	}
	if (detail::AnyPrefix(name, cover)) {
		return Move::Cover;
	}
	if (detail::AnyPrefix(name, climbing)) {
		return Move::Climbing;
	}
	if (std::strcmp(name, "UMovementState@@") == 0) {
		return Move::Moving;
	}
	return Move::Other;
}

inline const char* MoveWord(Move move) {
	switch (move) {
	case Move::Moving:
		return "moving";
	case Move::Cover:
		return "cover";
	case Move::HandToHand:
		return "hand to hand";
	case Move::Climbing:
		return "climbing";
	case Move::MarkExecute:
		return "mark and execute";
	case Move::Other:
		return "other";
	default:
		return "none";
	}
}

}  // namespace blvr::vr
