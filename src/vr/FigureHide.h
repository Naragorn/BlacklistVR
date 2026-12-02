#pragma once

#include "core/Types.h"

namespace blvr::vr {

// The player's figure kept out of the eyes' pictures in first person.
//
// The view then stands inside the figure, and its head and helmet fill the
// picture (measured 2026-12-02, run win-fp). The game has its own way to
// leave an actor out of ONE viewport's views (game/Sites.h,
// HideActorForViewport): a list in the actor's render node of the viewports
// it is not drawn for. Nothing of the actor itself changes - its place, its
// collision, its animation, what the game's people see of it - and views
// into render targets, which have viewports of their own, keep it.
//
// Hidden every tick while it is wanted: the game shows the figure itself
// now and then (READ: its own first-person switch 0x00DA6B10 and three
// more callers of the show function), and a figure whose mesh is built
// anew starts with an empty list (DERIVED).

// Whether the figure is wanted out of the picture. `stays`: [VR]
// FirstPersonFigure. A shot the game directs shows the figure from outside.
inline bool FigureUnwanted(bool firstPerson, bool stays, bool cameraFollowsFigure) {
	return firstPerson && !stays && cameraFollowsFigure;
}

// Whether an actor of this class (its RTTI name) is a figure: a pawn. The
// view of a menu or of the start screen is rendered for the controller
// itself (MEASURED: `.?AVACharacterControl@@` at tick 0, `.?AVAEPlayerPawn@@`
// in the Paladin and in the mission; docs/engine.md).
inline bool IsFigureClass(const char* rttiName) {
	if (rttiName == nullptr) {
		return false;
	}
	for (const char* at = rttiName; *at != 0; ++at) {
		if (at[0] == 'P' && at[1] == 'a' && at[2] == 'w' && at[3] == 'n') {
			return true;
		}
	}
	return false;
}

// What is hidden now: the figure and the viewport it is hidden for.
struct FigureHidden {
	void* figure = nullptr;
	void* viewport = nullptr;
};

enum class FigureStep : UInt8 { Nothing, Hide, Show };

struct FigureOrder {
	FigureStep step = FigureStep::Nothing;
	void* figure = nullptr;
	void* viewport = nullptr;
};

// What to do in this tick. `figure`: the actor the player's view is rendered
// for where that is a figure, else null. Shown again only while it is still
// that actor and that viewport: one remembered from before a menu or a new
// level may be gone, and is not touched.
inline FigureOrder PlanFigure(FigureHidden& hidden, bool unwanted, void* figure, void* viewport) {
	if (unwanted && figure != nullptr && viewport != nullptr) {
		hidden = {figure, viewport};
		return {FigureStep::Hide, figure, viewport};
	}
	const FigureHidden was = hidden;
	hidden = {};
	if (!unwanted && was.figure != nullptr && was.figure == figure && was.viewport == viewport) {
		return {FigureStep::Show, figure, viewport};
	}
	return {};
}

// A node's list of the viewports it is hidden for: whether it holds this
// viewport's key. For the log's check that a hide arrived
// (game/EngineLayout.h, kNodeHiddenFor). A count beyond the limit is no
// such list's.
constexpr UInt32 kListLimit = 64;
inline bool ListHolds(const UInt32* keys, UInt32 count, UInt32 key) {
	if (keys == nullptr || count > kListLimit) {
		return false;
	}
	for (UInt32 i = 0; i < count; ++i) {
		if (keys[i] == key) {
			return true;
		}
	}
	return false;
}

}  // namespace blvr::vr
