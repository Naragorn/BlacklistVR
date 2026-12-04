#pragma once

#include <cmath>

#include "core/Types.h"

namespace blvr::vr {

// Cover taken by leaning on a wall ([VR] LeanCover). Pure; the caller is
// vr/LeanCoverGame.cpp.
//
// Leaning on a wall moves the head over the hips towards it - the back to a
// wall behind, a shoulder to one beside. So: while the figure stands (the
// stick let go) and the player's head has stood a hand's width over the hips
// one way for a quarter second, the game is asked for a wall that way, by the
// same probe its cover button runs (game/Sites.h, CoverSearch: a box swept
// from the figure; READ). Is one there, the cover button is pressed - the
// game then takes cover at the wall the probe found. In cover, leaning away
// from the wall as far for a moment presses it again, out of cover (READ:
// the cover's state leaves by the button; GUESSED that this is the button's
// meaning there - a run tells).

constexpr float kLeanInMetres = 0.10f;   // the head over the hips towards a wall
constexpr float kLeanOutMetres = 0.08f;  // and away from it, in cover
constexpr UInt32 kLeanHoldMs = 250;
constexpr UInt32 kLeanOutHoldMs = 300;
constexpr UInt32 kProbeAgainMs = 1000;
constexpr UInt32 kCoverPressMs = 100;    // the button held this long
constexpr UInt32 kCoverPauseMs = 1000;   // after a press, nothing new this long

struct LeanInput {
	bool known = false;           // the player's body is known
	float leanX = 0.0f, leanY = 0.0f;  // the head over the hips, the engine's x and y, metres
	bool inCover = false;         // the figure is in cover (vr/FigureMove.h)
	bool walking = false;         // the stick is pushed
	UInt32 nowMs = 0;
};

struct LeanStep {
	bool probe = false;           // ask the game for a wall along (dirX, dirY)
	float dirX = 0.0f, dirY = 0.0f;
	bool press = false;           // the cover button is down
};

class LeanCover {
public:
	LeanStep Step(const LeanInput& in) {
		LeanStep step;
		step.press = pressing_ && in.nowMs - pressFrom_ < kCoverPressMs;
		pressing_ = step.press;
		if (!in.known || step.press) {
			leaning_ = away_ = false;
			return step;
		}
		const bool paused = in.nowMs - pauseFrom_ < kCoverPauseMs && pausedOnce_;
		if (in.inCover) {
			leaning_ = false;
			const float away = -(in.leanX * wallX_ + in.leanY * wallY_);
			if (away < kLeanOutMetres) {
				away_ = false;
			} else if (!away_) {
				away_ = true;
				awayFrom_ = in.nowMs;
			} else if (in.nowMs - awayFrom_ >= kLeanOutHoldMs && !paused) {
				Press(in.nowMs);
				step.press = true;
				away_ = false;
			}
			return step;
		}
		away_ = false;
		const float length = std::sqrt(in.leanX * in.leanX + in.leanY * in.leanY);
		if (in.walking || length < kLeanInMetres) {
			leaning_ = false;
			return step;
		}
		if (!leaning_) {
			leaning_ = true;
			leanFrom_ = in.nowMs;
		}
		const bool again = !probedOnce_ || in.nowMs - probedAt_ >= kProbeAgainMs;
		if (in.nowMs - leanFrom_ >= kLeanHoldMs && !paused && again && !awaiting_) {
			step.probe = true;
			step.dirX = in.leanX / length;
			step.dirY = in.leanY / length;
			wallX_ = step.dirX;
			wallY_ = step.dirY;
			probedOnce_ = awaiting_ = true;
			probedAt_ = in.nowMs;
		}
		return step;
	}

	// What the game's probe found for the last asked.
	void Probed(bool wall, UInt32 nowMs) {
		awaiting_ = false;
		if (wall) {
			Press(nowMs);
		}
	}

private:
	void Press(UInt32 nowMs) {
		pressing_ = true;
		pressFrom_ = nowMs;
		pausedOnce_ = true;
		pauseFrom_ = nowMs;
	}

	bool leaning_ = false, away_ = false, awaiting_ = false, pressing_ = false;
	bool probedOnce_ = false, pausedOnce_ = false;
	UInt32 leanFrom_ = 0, awayFrom_ = 0, probedAt_ = 0, pressFrom_ = 0, pauseFrom_ = 0;
	float wallX_ = 0.0f, wallY_ = 0.0f;
};

}  // namespace blvr::vr
