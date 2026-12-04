#pragma once

#include <cmath>

#include "core/Types.h"
#include "vr/ChasmLink.h"

namespace blvr::vr {

// What the player's hands ask for, as the game's gamepad. Pure decisions; the
// caller is vr/HandInputGame.cpp.
//
// The Chasms VR Framework's runtime reads the controllers and says what the
// player wants in its own words - an action held or pressed, a stick's push
// by where the head looks, a turn (vr/ChasmLink.h, LinkHands). The game is
// played with a gamepad's keys, and those it gets: a key event for a button
// as its own input update makes one (docs/engine.md, "A pad's buttons and
// triggers reach the game as key events"), the left stick's two axes.

// The framework's actions the game has a key for (READ: the protocol's
// Action, lib.rs).
namespace act {
constexpr int kFire = 0, kAimDownSights = 1, kJump = 2, kCrouch = 3, kSprint = 4, kUse = 5, kUseHold = 6, kReload = 7,
              kNextWeapon = 9, kPrevWeapon = 10, kMenu = 11, kFlashlight = 12, kThrow = 14, kMelee = 15, kGestureHeadTop = 18, kGestureChest = 19,
              kMenuAccept = 22,
              kMenuBack = 23, kMenuUp = 24, kMenuDown = 25, kMenuLeft = 26, kMenuRight = 27;
constexpr int kCount = 64;
}  // namespace act

// The game's numbers for a pad's buttons, sixteen in a row, and for the left
// stick's axes (MEASURED: run win-pad-buttons; docs/engine.md).
namespace pad {
constexpr UInt32 kFirst = 0xC8, kCount = 16;
constexpr UInt32 kA = 0xC8, kB = 0xC9, kX = 0xCA, kY = 0xCB, kLeftShoulder = 0xCC, kRightShoulder = 0xCD, kBack = 0xCE,
                 kStart = 0xCF, kLeftStick = 0xD0, kRightStick = 0xD1, kRightTrigger = 0xD2, kLeftTrigger = 0xD3, kUp = 0xD4,
                 kRight = 0xD5, kDown = 0xD6, kLeft = 0xD7;
constexpr UInt32 kLeftStickX = 0xE0, kLeftStickY = 0xE1;
// The triggers as axes, which a pad gives beside their keys (READ: the
// game's input update, docs/engine.md). The left one is E8h (MEASURED: the
// stand-in pad's left trigger pulled, the game got E8h - run
// win-closer-state), which leaves E3h for the right (DERIVED).
constexpr UInt32 kLeftTriggerAxis = 0xE8, kRightTriggerAxis = 0xE3;
}  // namespace pad

// The pad's key for an action, 0 for none. What the game does with each
// button is READ in two guides that agree (GameFAQs' walkthrough, "taken
// directly from in-game materials"; Eurogamer's table): the triggers aim and
// shoot; A uses, climbs and - held - sprints; the left stick pressed
// crouches, the right reloads; X is hand to hand; the left shoulder a gadget;
// the directional pad: up the goggles, right the pistol, down the other
// weapon; B takes cover. Cover is a hand's grip squeezed on top of the head
// (the framework's gesture there, either hand; MEASURED: run win-chasm-moves of
// 2026-12-04 11:53, the left hand's in first and in third person). A first
// way to reach it, to see what the game does with cover in first person;
// leaning on a wall is the aim. The chest's grip is not used: in that run the
// left hand's never came (READ, the framework's mechanics.rs: it leaves the
// off hand's out while its own magazine is not "in"; that with the game's
// guns it never is, is DERIVED from the run), the right hand's did - but that hand holds the gun, and a
// hand that holds something makes no gesture. Not reached by any action yet:
// mark (the right shoulder), execute (Y), the special weapon (left), the
// whistle (Back).
inline UInt32 KeyOf(int action) {
	switch (action) {
	case act::kFire:
		return pad::kRightTrigger;
	case act::kAimDownSights:
		return pad::kLeftTrigger;
	case act::kJump:
	case act::kSprint:
	case act::kUse:
	case act::kMenuAccept:
		return pad::kA;
	case act::kCrouch:
		return pad::kLeftStick;
	case act::kReload:
		return pad::kRightStick;
	case act::kNextWeapon:
	case act::kMenuDown:
		return pad::kDown;
	case act::kPrevWeapon:
	case act::kMenuRight:
		return pad::kRight;
	case act::kMenu:
		return pad::kStart;
	case act::kFlashlight:
	case act::kMenuUp:
		return pad::kUp;
	case act::kThrow:
		return pad::kLeftShoulder;
	case act::kMelee:
		return pad::kX;
	case act::kGestureHeadTop:
	case act::kMenuBack:
		return pad::kB;
	case act::kMenuLeft:
		return pad::kLeft;
	default:
		return 0;
	}
}

// Whether an action's key is down as long as the hand holds it. The others
// are presses: the framework counts them and the key gets a pulse.
inline bool IsHeld(int action) {
	switch (action) {
	case act::kFire:
	case act::kAimDownSights:
	case act::kJump:
	case act::kSprint:
	case act::kMenuUp:
	case act::kMenuDown:
	case act::kMenuLeft:
	case act::kMenuRight:
		return true;
	default:
		return false;
	}
}

// How long a held action's key stays down after the hand stops holding it.
// Only the aim's: the framework says "the sight is at the eye" from where the
// gun is, and a shot's kick takes it off the eye for a few frames (MEASURED:
// 50 ms, docs/status.md) - the game's aim would end and begin again.
constexpr UInt32 kAimReleaseMs = 250;

inline UInt32 ReleaseDelayMs(int action) { return action == act::kAimDownSights ? kAimReleaseMs : 0; }

// How long a press holds its key down (the framework's own adapter kit holds
// one 0.12 s for a game that asks its keys' state; READ: its actions.rs).
constexpr UInt32 kPulseMs = 120;

// The pad of a tick: bit n is the key pad::kFirst + n, down; the left stick
// by the camera, -1..1, to the right and forward.
struct PadWish {
	UInt32 down = 0;
	float strafe = 0.0f, forward = 0.0f;
};

class HandKeys {
public:
	// `hands`: null while the runtime gives none (not connected, no frame) -
	// everything is up then, and the counts are forgotten, so that what was
	// pressed meanwhile is not played later. `headRight`: how far the head
	// looks to the right of the game's camera, radians - the stick's push is
	// by the head, the game walks by its camera. `nowMs`: any clock that
	// only wraps.
	PadWish Update(const chasm::LinkHands* hands, float headRight, UInt32 nowMs) {
		PadWish wish;
		if (hands == nullptr) {
			known_ = false;
			for (UInt32 index = 0; index < pad::kCount; ++index) {
				pulsing_[index] = false;
				lingering_[index] = false;
			}
			return wish;
		}
		for (int action = 0; action < act::kCount; ++action) {
			const UInt32 key = KeyOf(action);
			const bool pressed = known_ && hands->presses[action] != seen_[action];
			seen_[action] = hands->presses[action];
			if (key == 0) {
				continue;
			}
			const UInt32 index = key - pad::kFirst;
			if (IsHeld(action)) {
				if ((hands->held >> action) & 1u) {
					wish.down |= 1u << index;
					lingering_[index] = ReleaseDelayMs(action) != 0;
					heldLast_[index] = nowMs;
				} else if (lingering_[index] && nowMs - heldLast_[index] < ReleaseDelayMs(action)) {
					wish.down |= 1u << index;
				} else if (ReleaseDelayMs(action) != 0) {
					lingering_[index] = false;
				}
			} else if (pressed) {
				pulsing_[index] = true;
				pulseBegan_[index] = nowMs;
			}
		}
		known_ = true;
		for (UInt32 index = 0; index < pad::kCount; ++index) {
			if (pulsing_[index] && nowMs - pulseBegan_[index] >= kPulseMs) {
				pulsing_[index] = false;
			}
			if (pulsing_[index]) {
				wish.down |= 1u << index;
			}
		}
		if ((hands->flags & chasm::kHandsMenuMode) == 0) {
			Walk(*hands, headRight, wish);
		}
		return wish;
	}

private:
	static void Walk(const chasm::LinkHands& hands, float headRight, PadWish& wish) {
		float x = hands.moveXy[0], y = hands.moveXy[1];
		const float length = std::sqrt(x * x + y * y);
		if (length > 1.0f) {
			x /= length;
			y /= length;
		}
		const float sine = std::sin(headRight), cosine = std::cos(headRight);
		wish.strafe = y * sine + x * cosine;
		wish.forward = y * cosine - x * sine;
	}

	bool known_ = false;
	UInt16 seen_[act::kCount] = {};
	bool pulsing_[pad::kCount] = {};
	UInt32 pulseBegan_[pad::kCount] = {};
	bool lingering_[pad::kCount] = {};  // a key that waits before it comes up was held (ReleaseDelayMs)
	UInt32 heldLast_[pad::kCount] = {};
};

// Whether an axis is given to the game this tick: while it is pushed, and
// once more when it is let go. An axis at rest is left alone - the player's
// own pad or keys may be moving the figure.
inline bool AxisGoes(float now, float last) { return now != 0.0f || last != 0.0f; }

// Whether a key event of the game's own is kept from it: the release of a pad
// key the hands hold down. The game's input update lets go, in the same call,
// of every key that is down in its table and that neither a pad of its own
// nor the keyboard holds (READ: the loop at 0x01AF3A20; MEASURED: its release
// of a key given comes every tick - docs/engine.md) - a
// key given by the plugin would be up again before the game's logic runs.
// `down`: the pad's keys as the hands last gave them (PadWish::down).
inline bool KeepsDown(UInt32 down, int key, int action, int releaseAction) {
	if (action != releaseAction || key < static_cast<int>(pad::kFirst) || key >= static_cast<int>(pad::kFirst + pad::kCount)) {
		return false;
	}
	return ((down >> (static_cast<UInt32>(key) - pad::kFirst)) & 1u) != 0;
}

// A trigger's axis for the pad's keys of a tick: pulled through while the
// trigger's key is down. A pad gives the game both, the key and the axis.
inline float TriggerAxis(UInt32 down, UInt32 key) { return ((down >> (key - pad::kFirst)) & 1u) != 0 ? 1.0f : 0.0f; }

// The key events between one tick's pad and the next: those that come up
// first, then those that go down, each in the keys' order.
struct KeyChange {
	UInt32 key = 0;
	bool down = false;
};

inline UInt32 KeyChanges(UInt32 before, UInt32 now, KeyChange out[pad::kCount]) {
	UInt32 count = 0;
	for (int pass = 0; pass < 2; ++pass) {
		const bool down = pass == 1;
		const UInt32 changed = down ? (now & ~before) : (before & ~now);
		for (UInt32 index = 0; index < pad::kCount; ++index) {
			if ((changed >> index) & 1u) {
				out[count++] = {pad::kFirst + index, down};
			}
		}
	}
	return count;
}

// The turning the runtime asks for. It gives the total so far, radians,
// wrapped at half a turn, to the right positive (READ: the protocol's
// TrackingControl, "the adapter applies the change since the last value it
// saw"; its mechanics.rs adds for the stick pushed right). The game's camera
// turns in 65536ths of a turn, to the right positive.
class TurnLedger {
public:
	// The camera's turn for this tick, the engine's units. The first total
	// seen is where the plugin starts: turns of before are not played.
	SInt32 Step(float total) {
		if (!known_) {
			known_ = true;
			applied_ = total;
			return 0;
		}
		const float kPi = 3.14159265358979f;
		float change = total - applied_;
		while (change > kPi) {
			change -= 2.0f * kPi;
		}
		while (change < -kPi) {
			change += 2.0f * kPi;
		}
		applied_ = total;
		return static_cast<SInt32>(std::lround(change * (65536.0f / (2.0f * kPi))));
	}
	// The total answered for, for the game's state (LinkTracking, appliedTurn).
	float Applied() const { return applied_; }
	void Forget() { known_ = false; }

private:
	bool known_ = false;
	float applied_ = 0.0f;
};

}  // namespace blvr::vr
