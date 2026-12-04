#pragma once

#include <cmath>

#include "core/Types.h"
#include "game/EngineTypes.h"
#include "vr/FigureMove.h"

namespace blvr::vr {

// The figure walked by the stick at once in first person ([VR] DirectWalk).
// Pure; the caller is vr/DirectWalkGame.cpp.
//
// Sam's walk is driven by his animation, not by a speed and a ramp of the
// engine's (READ, 2026-12-04, the DirectX 11 executable): the root-motion step
// of his animation model (0x009B0980, CSCAnimModel's vtable +4Ch) sets the
// pawn's velocity to the animation root's move of the frame over the frame's
// time (0x009B2A60), then runs the pawn's physics, which sweeps the pawn by
// that velocity (physWalking 0x006268F0). The ramp is the animations'
// own: start, plant, stop and turn clips the walking state plays
// (UMovementState's tick 0x015AC970). Watched from inside that is heavy - the
// player, 2026-12-04: starting, stopping and turning feel sluggish. So in
// first person, while the figure walks (its state is UMovementState), the
// velocity is set again between the two (game/Sites.h, RootVelocity): along
// the direction the game itself took from the stick (the controller's,
// written by MoveDirection 0x00E71240 at +578h with the stick's share at
// +584h), at the stick's share of a full speed, at once; up and down stay the
// game's. The legs still play their clips: in first person they are not
// seen, from outside the feet would slide.

inline bool WalkDirectly(bool enabled, bool firstPerson, bool cameraFollowsFigure, Move move) {
	return enabled && firstPerson && cameraFollowsFigure && move == Move::Moving;
}

// The velocity: `gameVelocity` the game's own, (dirX, dirY) the direction the
// stick asks (any length), `share` how far the stick is pushed (0..1),
// `fullSpeed` engine units a second.
constexpr float kWalkDeadShare = 0.05f;

inline game::Vector DirectVelocity(const game::Vector& gameVelocity, float dirX, float dirY, float share, float fullSpeed) {
	const float length = std::sqrt(dirX * dirX + dirY * dirY);
	if (share < kWalkDeadShare || length < 1e-4f) {
		return {0.0f, 0.0f, gameVelocity.z};
	}
	const float speed = (share > 1.0f ? 1.0f : share) * fullSpeed;
	return {dirX / length * speed, dirY / length * speed, gameVelocity.z};
}

// The engine's yaw of a way across (0 along x, 16384 along y, a whole turn
// 65536), up and down left out.
inline SInt32 YawOfForward(const game::Vector& forward) {
	const float radians = std::atan2(forward.y, forward.x);
	return static_cast<SInt32>(std::lround(radians * (65536.0f / 6.28318531f))) & 0xFFFF;
}

// The yaw the figure faces for a forward of the player's body (the runtime's
// hips, in the engine's space); false where it has no way across.
inline bool FacingYaw(const game::Vector& forward, SInt32& yaw) {
	if (forward.x * forward.x + forward.y * forward.y < 1e-6f) {
		return false;
	}
	yaw = YawOfForward(forward);
	return true;
}

}  // namespace blvr::vr
