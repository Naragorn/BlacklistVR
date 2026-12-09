#pragma once

#include <cmath>

#include "core/Types.h"
#include "game/EngineLayout.h"
#include "vr/ChasmLink.h"
#include "vr/ChasmSpace.h"
#include "vr/FigureHide.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// The game's own weapon in the player's hand, for first person on a runtime
// that tracks a gun in the hand and draws none of it (vr/HandGun.h): the
// game's weapon is to be drawn where that hand is. Pure decisions; the caller
// is vr/HandWeaponGame.cpp. So far a reconnaissance: what the game holds
// about the weapon in the hand, and where its place is worked out.

// The weapon in the pawn's hand and what is on it - its silencer, its sights:
// actors of their own, placed from the weapon's bones. `Memory`: as for
// vr/FigureHide.h, PartsOf. Nothing here says an entry IS an actor still.
template <class Memory>
FigureParts InHandParts(const Memory& memory, UInt32 pawn) {
	FigureParts parts;
	UInt32 weapon = 0;
	if (pawn == 0 || !memory.Word(pawn + game::kPawnItemInHand, weapon) || weapon == 0) {
		return parts;
	}
	parts.Add(weapon);
	AddListed(memory, weapon + game::kWeaponAttachments, parts);
	return parts;
}

// A set without the actors of another, in its order.
inline FigureParts Without(const FigureParts& all, const FigureParts& kept) {
	FigureParts rest;
	for (UInt32 i = 0; i < all.count; ++i) {
		if (!kept.Holds(all.actor[i])) {
			rest.Add(all.actor[i]);
		}
	}
	return rest;
}

// The gun the runtime's hands have, as a pose in the plugin's tracking space:
// its own origin and its axes, the barrel along the pose's forward. False
// while the runtime gives its pose in no tracking space - it does for a gun
// held or in its holster (READ: the protocol's world.rs, OS_TRACKING), not
// for one that lies in its world.
inline bool GunPose(const chasm::LinkGun& gun, Pose& out) {
	if ((gun.flags & chasm::kGunTracking) == 0) {
		return false;
	}
	out = chasm::FromLink(gun.pose);
	return true;
}

// Where the weapon model's root stands from the gun's own origin, metres
// along the gun's axes: the runtime's gun has its origin at its middle, the
// game's model where its artist put it.
struct WeaponFit {
	float ahead = 0.0f, right = 0.0f, up = 0.0f;
};

// The place of the weapon model's root in the engine's space, for a gun whose
// origin and axes are known there (vr/VrMath.h, AxesInEngine).
inline game::Vector RootPlace(const EngineAxes& gun, const WeaponFit& fit, float unitsPerMetre) {
	const float ahead = fit.ahead * unitsPerMetre, right = fit.right * unitsPerMetre, up = fit.up * unitsPerMetre;
	return {gun.location.x + gun.forward.x * ahead + gun.right.x * right + gun.up.x * up,
	        gun.location.y + gun.forward.y * ahead + gun.right.y * right + gun.up.y * up,
	        gun.location.z + gun.forward.z * ahead + gun.right.z * right + gun.up.z * up};
}

// The quaternion the game's bones have for three axes in the engine's space
// (forward, right, up - the actor's x, y, z): x, y, z, w of the matrix whose
// columns are the axes. MEASURED (run win-chasm-weapon-hand, 2026-12-02): 99
// pairs of the root the game worked out for the weapon in the hand and the
// rotation its model then wrote to the weapon's actor agree with this, a
// standing weapon to four places (pitch -2600 yaw 26884 roll 773 with
// -0.1296 -0.0007 0.9537 0.2715), a moving one within 1.4 degrees. A
// quaternion and its negative are the same turn.
inline void QuatOfAxes(const game::Vector& forward, const game::Vector& right, const game::Vector& up, float out[4]) {
	// The matrix whose columns are the three axes, to a quaternion: the
	// largest of the four squares is the divisor, so none is near zero.
	const float m00 = forward.x, m11 = right.y, m22 = up.z;
	const float trace = m00 + m11 + m22;
	if (trace > 0.0f) {
		const float s = std::sqrt(trace + 1.0f) * 2.0f;
		out[0] = (right.z - up.y) / s;
		out[1] = (up.x - forward.z) / s;
		out[2] = (forward.y - right.x) / s;
		out[3] = 0.25f * s;
	} else if (m00 > m11 && m00 > m22) {
		const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
		out[0] = 0.25f * s;
		out[1] = (right.x + forward.y) / s;
		out[2] = (up.x + forward.z) / s;
		out[3] = (right.z - up.y) / s;
	} else if (m11 > m22) {
		const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
		out[0] = (right.x + forward.y) / s;
		out[1] = 0.25f * s;
		out[2] = (up.y + right.z) / s;
		out[3] = (up.x - forward.z) / s;
	} else {
		const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
		out[0] = (up.x + forward.z) / s;
		out[1] = (up.y + right.z) / s;
		out[2] = 0.25f * s;
		out[3] = (forward.y - right.x) / s;
	}
}

// The root of the weapon's model as the game works it out (game/Sites.h,
// AttachedRoot): a quaternion and a place. Its scale stays the game's.
struct WeaponRoot {
	float turn[4] = {0.0f, 0.0f, 0.0f, 1.0f};
	game::Vector place;
};

// The root that puts the weapon's model where the runtime's gun is: the
// model's axes are the gun's (the barrel along x, as the game's own aiming
// has it - MEASURED in the same run: with the figure aiming the weapon's
// actor has the camera's yaw and no pitch).
inline WeaponRoot RootOf(const EngineAxes& gun, const WeaponFit& fit, float unitsPerMetre) {
	WeaponRoot root;
	QuatOfAxes(gun.forward, gun.right, gun.up, root.turn);
	root.place = RootPlace(gun, fit, unitsPerMetre);
	return root;
}

// When the weapon's root is put at the runtime's gun, and when the weapon is
// drawn apart from the hidden figure. Only while the figure is unwanted in
// the pictures (vr/FigureHide.h, FigureUnwanted): with the figure drawn its
// weapon is in its hand. A gun the runtime no longer gives hides the weapon
// with the rest at once, but its root stays put for a few ticks more - the
// hide is a command the renderer runs up to two ticks later, and in those the
// weapon would show in the figure's hand.
constexpr UInt32 kWeaponHoldTicks = 4;
struct WeaponStep {
	bool placed = false;  // the root is put at the gun (the gun's last place while only held)
	bool shown = false;   // the weapon is left out of the figure's hide
};
class WeaponAtHand {
public:
	WeaponStep Tick(bool figureUnwanted, bool gunKnown) {
		if (!figureUnwanted) {
			left_ = 0;
			return {};
		}
		if (gunKnown) {
			left_ = kWeaponHoldTicks;
			return {true, true};
		}
		if (left_ == 0) {
			return {};
		}
		--left_;
		return {true, false};
	}

private:
	UInt32 left_ = 0;
};

// Whether the weapon in Sam's hand, with what is on it, is kept out of the
// pictures although his body is drawn: in first person with the body posed
// to the player's hands ([VR] FigureBody), where the weapon is to stand at
// the runtime's gun, while the runtime gives no gun to stand it at - let go
// of away from its holster, it lies in the runtime's room, which gives no
// place for it. The player's hand is empty then. Left to the game, the
// weapon was drawn in Sam's posed hand and what is on it somewhere else: the
// parts' models work their place out from Sam's hand as his animation has it,
// not as the plugin posed it (READ 2026-12-09: CAttachementAnimModel's update
// 0x009783E0 rebuilds the chain to the hand from the figure's local pose;
// SEEN in the headset the same day, the captures at 136 s and 211 s: a sight
// and a silencer afloat a metre from the weapon).
inline bool HandPartsHidden(bool bodyPosed, bool weaponAtGun, bool shownAtGun) { return bodyPosed && weaponAtGun && !shownAtGun; }

// Whether an offset handed to the game's AttachedRoot is the weapon in the
// hand's: the attach record's own floats (`watch`, by address), or a copy of
// them. The game's own working out of a model (CSCAnimModel's update
// 0x00996B20, READ 2026-12-09) hands in a copy, and what it works out is what
// the weapon's mesh is drawn from once Sam's body is drawn: MEASURED (run
// win-chasm-parts of 2026-12-09 23:05, [VR] FigureBody): the weapon's actor
// and what is on it stood at the runtime's gun, level, and the pistol's mesh
// hung barrel down in Sam's posed hand - the copy's root was the game's. A
// copy is known by its numbers (`value`, the record's as the tick began); the
// record's change over a tick was 0.006 of a unit (the same run), other
// models' offsets lie units away.
constexpr float kOffsetCopyWithin = 0.1f;
inline bool IsWeaponOffset(const float* offset, const float* watch, const float value[3]) {
	if (offset == nullptr || watch == nullptr) {
		return false;
	}
	if (offset == watch) {
		return true;
	}
	for (UInt32 i = 0; i < 3; ++i) {
		const float d = offset[i] - value[i];
		if (d > kOffsetCopyWithin || d < -kOffsetCopyWithin) {
			return false;
		}
	}
	return true;
}

// How often, from where and when in a tick the game works out the place of
// the weapon in the hand (game/Sites.h, AttachedRoot). The tick's parts: 0
// from the game's tick start to the plugin's renders, 1 from there on.
struct RootTally {
	static constexpr UInt32 kCallers = 8;
	UInt32 calls[2] = {};
	UInt32 otherThread = 0;            // of them, not on the game's thread
	UInt32 caller[kCallers] = {};      // return addresses, each once
	UInt32 callerCalls[kCallers] = {};
	float callerPlace[kCallers][3] = {};  // the place each of them was last given
	UInt32 callers = 0;
	UInt32 unlisted = 0;               // calls from callers beyond the table
	float turn[4] = {};                // the root last worked out: its quaternion
	float last[3] = {};                // and its place

	// `root`: the ten floats the game worked out (a quaternion, a place, a
	// scale), or null.
	void Add(UInt32 part, UInt32 returnAddress, bool gameThread, const float* root) {
		++calls[part == 0 ? 0 : 1];
		if (!gameThread) {
			++otherThread;
		}
		if (root != nullptr) {
			for (UInt32 i = 0; i < 4; ++i) {
				turn[i] = root[i];
			}
			for (UInt32 i = 0; i < 3; ++i) {
				last[i] = root[4 + i];
			}
		}
		for (UInt32 i = 0; i < callers; ++i) {
			if (caller[i] == returnAddress) {
				++callerCalls[i];
				Keep(i, root);
				return;
			}
		}
		if (callers < kCallers) {
			caller[callers] = returnAddress;
			callerCalls[callers] = 1;
			Keep(callers, root);
			++callers;
		} else {
			++unlisted;
		}
	}

	// The place of `root` kept for the caller at `index`.
	void Keep(UInt32 index, const float* root) {
		for (UInt32 i = 0; root != nullptr && i < 3; ++i) {
			callerPlace[index][i] = root[4 + i];
		}
	}
};

}  // namespace blvr::vr
