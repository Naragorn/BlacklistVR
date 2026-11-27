#pragma once

#include "core/Types.h"

namespace blvr::vr {

// Head-gaze aiming: the game's camera - and with it the aim, the crosshair
// and the way the third-person camera circles the player - follows where the
// head looks. Mouse or stick still turn: they turn the body, and the head's
// direction rides on it.
//
// How, without touching the game's input: the game adds the player's turn to
// its camera's heading every tick. So each tick, before the camera is told
// where to look,
//   - what the heading has moved since it was last written is the player's
//     turn, and goes into the body's heading;
//   - the camera gets the body's heading plus the head's, and the head's
//     pitch (the player's own pitch input is dropped: looking up and down is
//     the head's alone).
// The picture is rendered from the body's heading plus the head's full pose,
// so it never waits for the camera to follow.
//
// Angles are the engine's: 65536 units to the turn, yaw positive to the
// right, pitch positive up. Pure; tests/HeadAimTest.cpp.

constexpr SInt32 kUnitsPerTurn = 65536;

// An angle difference as the shortest way round: -32768 .. 32767.
inline SInt32 WrapUnits(SInt32 units) {
	return static_cast<SInt32>(static_cast<SInt16>(static_cast<UInt16>(units)));
}

struct AimTarget {
	SInt32 cameraYaw = 0;    // what to write into the game's camera
	SInt32 cameraPitch = 0;
	SInt32 bodyYaw = 0;      // the heading the head's pose is relative to
};

class HeadAim {
public:
	// The furthest the camera is asked to look up or down: a little short of
	// straight up, where a heading stops meaning anything.
	static constexpr SInt32 kPitchLimit = 15000;  // about 82 degrees

	// cameraYaw: the game camera's heading as it stands now. headYaw,
	// headPitch: the head's direction against its reference.
	AimTarget Update(SInt32 cameraYaw, SInt32 headYaw, SInt32 headPitch) {
		if (!m_started) {
			// The first tick, and the first after a recenter: the view must
			// not jump, so the body is whatever makes body + head the
			// camera's present heading.
			m_started = true;
			m_bodyYaw = WrapUnits(cameraYaw - headYaw);
		} else {
			m_bodyYaw = WrapUnits(m_bodyYaw + WrapUnits(cameraYaw - m_lastYaw));
		}
		AimTarget target;
		target.bodyYaw = m_bodyYaw;
		target.cameraYaw = WrapUnits(m_bodyYaw + headYaw);
		target.cameraPitch = headPitch > kPitchLimit ? kPitchLimit : (headPitch < -kPitchLimit ? -kPitchLimit : headPitch);
		m_lastYaw = target.cameraYaw;
		return target;
	}

	// Forget the body's heading: the next Update starts from the camera's.
	void Restart() { m_started = false; }
	bool Started() const { return m_started; }

private:
	bool m_started = false;
	SInt32 m_bodyYaw = 0;
	SInt32 m_lastYaw = 0;
};

}  // namespace blvr::vr
