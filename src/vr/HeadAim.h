#pragma once

#include <cmath>

#include "core/Types.h"

namespace blvr::vr {

// Head-gaze aiming: the game's camera - and with it the aim, the crosshair
// and the way the third-person camera circles the player - follows where the
// head looks. Mouse or stick still turn: they turn the body, and the head's
// direction rides on it. Looking up and down is the head's alone.
//
// How. The game keeps its camera's direction where BlacklistVR has not found
// it: every field that carries the heading is written anew each tick
// (measured 2026-11-27, runs win-head-aim and win-camera-sweep). What does
// turn the camera is look input, the mouse's own channel (measured: the
// camera probe). So the camera is STEERED, each tick, before the game's
// logic:
//   - where the camera should look is the body's heading plus the head's,
//     and the head's pitch;
//   - where it looks is read from the game;
//   - the difference goes in as look input, as much as closes most of it at
//     the gain the game has shown so far - units of turn to one unit of
//     input, learnt from what each tick's input did.
// The player's own horizontal look input is withheld from the game and
// handed in here instead: it turns the body, by the same gain. The vertical
// one is dropped by the caller. A turn the game makes with nothing sent and
// nothing handed in - a stick, a scripted turn - goes into the body too.
//
// The picture is rendered from the body's heading plus the head's full pose,
// so it never waits for the camera; what trails by a few ticks is the aim.
//
// Angles are the engine's: 65536 units to the turn, yaw positive to the
// right, pitch positive up. Look input: positive x turns right, positive y
// looks DOWN (measured). Pure; tests/HeadAimTest.cpp.

constexpr SInt32 kUnitsPerTurn = 65536;

// An angle difference as the shortest way round: -32768 .. 32767.
inline SInt32 WrapUnits(SInt32 units) {
	return static_cast<SInt32>(static_cast<SInt16>(static_cast<UInt16>(units)));
}

// What becomes of a look event of the player's on its way into the game
// while the camera is steered: the horizontal one turns the body (and is
// handed to HeadAim::Update), the vertical one is dropped - looking up and
// down is the head's alone - and everything else passes. While the camera is
// not steered (a film, a menu, no head pose) everything passes.
enum class LookEvent { Pass, TurnsBody, Dropped };

inline LookEvent SortLookEvent(bool steering, bool axisEvent, bool horizontal, bool vertical) {
	if (!steering || !axisEvent) {
		return LookEvent::Pass;
	}
	return horizontal ? LookEvent::TurnsBody : (vertical ? LookEvent::Dropped : LookEvent::Pass);
}

struct AimStep {
	float lookX = 0.0f;   // look input to send this tick
	float lookY = 0.0f;
	SInt32 bodyYaw = 0;   // the heading the head's pose is relative to
};

class HeadAim {
public:
	// The furthest the camera is asked to look up or down: a little short of
	// the game's own limit (measured: -15321 with the mouse held down).
	static constexpr SInt32 kPitchLimit = 15000;  // about 82 degrees
	// The gain taken before the game has shown its own (measured: 22 and 29
	// units of yaw to one unit of input, at two input rates).
	static constexpr float kFirstGain = 25.0f;
	static constexpr float kLeastGain = 2.0f;
	static constexpr float kMostGain = 200.0f;
	// Nothing is sent for a difference this small: 0.05 degrees.
	static constexpr SInt32 kCloseEnough = 10;
	// The most a tick's input may turn at the gain believed, and the most
	// input a tick whatever the gain.
	static constexpr float kMostTurn = 1500.0f;   // 8 degrees
	static constexpr float kMostInput = 200.0f;
	// A turn of the game's own counts from here: more than the camera sways.
	static constexpr SInt32 kOwnTurn = 40;        // 0.2 degrees

	// gameYaw, gamePitch: where the game's camera looks now. headYaw,
	// headPitch: the head's direction against its reference. playerTurn: the
	// player's own horizontal look input since the last call, withheld from
	// the game.
	AimStep Update(SInt32 gameYaw, SInt32 gamePitch, SInt32 headYaw, SInt32 headPitch, float playerTurn) {
		if (!m_started) {
			// The first tick, and the first after a recenter: the view must
			// not jump, so the body is whatever makes body + head the
			// camera's present heading.
			m_started = true;
			m_body = static_cast<float>(WrapUnits(gameYaw - headYaw));
		} else {
			const SInt32 turned = WrapUnits(gameYaw - m_lastYaw);
			Learn(m_gainX, static_cast<float>(turned), m_lastX);
			Learn(m_gainY, static_cast<float>(m_lastPitch - gamePitch), m_lastY);
			if (m_lastX == 0.0f && (turned >= kOwnTurn || turned <= -kOwnTurn)) {
				m_body += static_cast<float>(turned);
			}
		}
		m_body += m_gainX * playerTurn;
		const SInt32 body = WrapUnits(static_cast<SInt32>(std::lround(m_body)));
		m_body = static_cast<float>(body) + (m_body - std::round(m_body));

		const SInt32 wantedPitch = headPitch > kPitchLimit ? kPitchLimit : (headPitch < -kPitchLimit ? -kPitchLimit : headPitch);
		AimStep step;
		step.bodyYaw = body;
		step.lookX = Input(WrapUnits(body + headYaw - gameYaw), m_gainX);
		step.lookY = -Input(wantedPitch - gamePitch, m_gainY);
		m_lastYaw = gameYaw;
		m_lastPitch = gamePitch;
		m_lastX = step.lookX;
		m_lastY = step.lookY;
		return step;
	}

	// Forget the body's heading: the next Update starts from the camera's.
	// What has been learnt of the game's gain stays.
	void Restart() {
		m_started = false;
		m_lastX = m_lastY = 0.0f;
	}
	bool Started() const { return m_started; }
	float GainX() const { return m_gainX; }
	float GainY() const { return m_gainY; }

private:
	// The share of a difference one tick's input goes for. Less than all of
	// it: the gain is an estimate, and the game may smooth what it is given.
	static constexpr float kShare = 0.6f;
	// An input smaller than this tells nothing about the gain.
	static constexpr float kTellingInput = 1.0f;

	// The input for a difference, at a gain: nothing when close enough,
	// limited in what it turns and in itself.
	static float Input(SInt32 difference, float gain) {
		if (difference <= kCloseEnough && difference >= -kCloseEnough) {
			return 0.0f;
		}
		float input = kShare * static_cast<float>(difference) / gain;
		float most = kMostTurn / gain;
		most = most > kMostInput ? kMostInput : most;
		return input > most ? most : (input < -most ? -most : input);
	}

	// What the last input did, taken into the gain: half way towards what
	// this tick showed, when the input was large enough to tell and the
	// answer is one a game could give.
	static void Learn(float& gain, float turned, float input) {
		if (input < kTellingInput && input > -kTellingInput) {
			return;
		}
		const float shown = turned / input;
		if (shown >= kLeastGain && shown <= kMostGain) {
			gain += 0.5f * (shown - gain);
		}
	}

	bool m_started = false;
	float m_body = 0.0f;
	float m_gainX = kFirstGain;
	float m_gainY = kFirstGain;
	SInt32 m_lastYaw = 0;
	SInt32 m_lastPitch = 0;
	float m_lastX = 0.0f;
	float m_lastY = 0.0f;
};

}  // namespace blvr::vr
