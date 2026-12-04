#pragma once

#include "core/Types.h"

namespace blvr::vr {

// When the runtime's snap turn goes into the game's camera. Pure decisions;
// the caller is vr/GazeHooks.cpp, the blend's fields vr/CameraBlend.cpp.
//
// The turn is added to the camera's working heading where its look step
// begins, and it holds while the camera's state is of kind 2 - the figure's
// own movement (MEASURED: runs win-chasm-hands). In kind 4 it is lost: that
// state is a blend from one state to the next (READ: CameraEntity_Blender,
// constructor 0x00D71910), whose look gives the state it comes from turned by
// the blend's share of the way to the next one - and at rest that share stays
// 0 until the figure moves or the look input wakes it (READ: its update
// 0x00D40C90). MEASURED: eight turns in a row lost at rest after the mission's
// entry, run play-test-chasm of 2026-12-03, 68.6 to 73.0 s. So a turn waits
// while the camera blends towards the figure's own camera, and the blend is
// ended the game's own way (its share set to the whole: what the constructor
// does for a blend of no length); the next tick's state is the one it blended
// to, and the turn goes in there. Towards anything else - a film, a menu - a
// turn is dropped, as the game's own stick could not turn it either.

constexpr int kCameraKindFigure = 2;  // the figure's own camera (_Mode, _FollowCam)
constexpr int kCameraKindBlend = 4;   // a blend between two (_Blender)

// Ticks a turn waits for a blend that was told to end. Nine of ten turns took
// within a tick of a blend's end in the run above (DERIVED: blends of 0.02 to
// 0.3 s); a blend that does not end is not the one this was built for.
constexpr UInt32 kTurnWaitTicks = 30;

enum class TurnStep {
	None,         // no turn
	Apply,        // `apply` goes into the camera's heading this tick
	EndBlend,     // the camera blends towards the figure's: end it, the turn waits
	DropBlocked,  // the camera is not the figure's and does not become it: dropped
	DropWaited,   // the blend did not end in kTurnWaitTicks: dropped
};

class TurnHold {
public:
	// `asked`: the turn the runtime asks for this tick, the engine's units.
	// `known`: the camera's state could be read; `kind` its kind, `toKind`
	// the kind a blend goes to (-1: not a blend, or not readable). `apply`:
	// the turn to put into the heading now, `dropped` one given up.
	TurnStep Step(SInt32 asked, bool known, int kind, int toKind, SInt32& apply, SInt32& dropped) {
		apply = 0;
		dropped = 0;
		waiting_ += asked;
		if (waiting_ == 0) {
			ticks_ = 0;
			return TurnStep::None;
		}
		if (known && kind == kCameraKindFigure) {
			apply = waiting_;
			Forget();
			return TurnStep::Apply;
		}
		if (known && kind == kCameraKindBlend && toKind == kCameraKindFigure) {
			if (ticks_ < kTurnWaitTicks) {
				++ticks_;
				return TurnStep::EndBlend;
			}
			dropped = waiting_;
			Forget();
			return TurnStep::DropWaited;
		}
		dropped = waiting_;
		Forget();
		return TurnStep::DropBlocked;
	}
	void Forget() {
		waiting_ = 0;
		ticks_ = 0;
	}

private:
	SInt32 waiting_ = 0;
	UInt32 ticks_ = 0;
};

}  // namespace blvr::vr
