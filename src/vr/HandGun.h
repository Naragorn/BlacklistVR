#pragma once

#include <cmath>

#include "core/Types.h"
#include "vr/ChasmLink.h"
#include "vr/HandInput.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// The gun in the player's hand, as the game's shots. Pure decisions; the
// caller is vr/HandInputGame.cpp.
//
// With its own body in the world the Chasms VR Framework's runtime keeps the
// trigger for its own hands: a gun is an object the game registers with it,
// the hand draws it from a holster, and the runtime counts its shots (READ:
// the protocol's world.rs, "a weapon's `shots` counter going up means one
// round was fired from its muzzle"; its rig/weapon.rs). The link registers a
// pistol while that body is wanted and gives its state back (vr/ChasmLink.h,
// LinkGun). Here that state becomes what the game is played with: a press of
// the pad's right trigger for a shot counted, a press of its right stick -
// the game's reload - when a magazine is seated, and the gun's line for the
// aim in the head's place.

// Which guns the runtime's hands get, by the state the runtime is told
// (vr/ChasmSpace.h, StateFlags): those the game carries (`carried`,
// vr/Armoury.h, GunsCarried) while its own body is wanted. None otherwise -
// an object of the game's alone makes the runtime draw its body and keep the
// trigger (READ: its session.rs, rig_active), which the game's own figure
// must not get.
inline UInt32 GunWanted(UInt32 stateFlags, UInt32 carried) {
	return (stateFlags & chasm::kStatePlayerRig) != 0 ? carried : chasm::kGunNone;
}

// Which gun and which registration of it a state is of: each gun counts its
// registrations itself, so a number alone may be either gun's.
inline UInt32 GunIdentity(const chasm::LinkGun& gun) { return (gun.generation << 2) | (gun.kind & 3u); }

// How many shots may wait for their press of the trigger. More than that at
// once is not the player's finger (the framework's own range takes four).
constexpr UInt32 kShotsWaiting = 4;

// The shots new in a tick. A count seen first, a gun registered anew and a
// count that fell are where the plugin starts: what was fired before is not
// fired later.
class ShotLedger {
public:
	UInt32 Step(const chasm::LinkGun* gun) {
		if (gun == nullptr) {
			known_ = false;
			return 0;
		}
		const bool counts = known_ && GunIdentity(*gun) == generation_ && gun->shots >= seen_;
		const UInt32 fresh = counts ? gun->shots - seen_ : 0;
		known_ = true;
		generation_ = GunIdentity(*gun);
		seen_ = gun->shots;
		return fresh < kShotsWaiting ? fresh : kShotsWaiting;
	}

private:
	bool known_ = false;
	UInt32 generation_ = 0;
	UInt32 seen_ = 0;
};

// The game's trigger for the shots counted: down for a shot, then up long
// enough for the game to see it let go before the next. The game's pistol
// fires once a press (MEASURED: six presses, six rounds; docs/engine.md).
constexpr UInt32 kShotDownMs = 80;
constexpr UInt32 kShotGapMs = 80;
// The long gun's press is shorter: the game's long gun fires on while its
// trigger is held (READ: fire mode 2 shoots every so often while the firing
// bit stays set, 0x00E563A0), and a press of 80 ms fired two rounds once in
// three (MEASURED: run win-chasm-weapons of 2026-12-04, 09:56 - three shots,
// four rounds). The first round goes at the press (0x00E566D0); a press of a
// few of the game's ticks is seen and ends before the next round.
constexpr UInt32 kLongGunShotDownMs = 30;

inline UInt32 ShotDownMs(UInt32 gunKind) { return gunKind == chasm::kGunRifle ? kLongGunShotDownMs : kShotDownMs; }

// And its gap: the runtime fires the long gun on at the game's own rate while
// its trigger is held (chasm/src/gun.rs, the game's fire), up to 800 rounds a
// minute - a shot every 75 ms - and each is a press of its own. Holding the
// game's trigger through them instead fired a round more each pull (MEASURED:
// run win-chasm-long-gun of 2026-12-04, 10:56: three shots, four rounds, three
// pulls in a row); a press of its own is the game's StartFire, one round at
// once (0x00E566D0).
constexpr UInt32 kLongGunShotGapMs = 30;

inline UInt32 ShotGapMs(UInt32 gunKind) { return gunKind == chasm::kGunRifle ? kLongGunShotGapMs : kShotGapMs; }

class ShotKeys {
public:
	// `nowMs`: any clock that only wraps. True while the trigger is down.
	// `downMs`, `gapMs`: how long a press holds the trigger and how long it is
	// let go before the next (ShotDownMs, ShotGapMs).
	bool Update(UInt32 fresh, UInt32 nowMs, UInt32 downMs = kShotDownMs, UInt32 gapMs = kShotGapMs) {
		waiting_ = waiting_ + fresh < kShotsWaiting ? waiting_ + fresh : kShotsWaiting;
		if (down_ && nowMs - since_ >= downMs) {
			down_ = false;
			since_ = nowMs;
		} else if (!down_ && waiting_ != 0 && (!pressed_ || nowMs - since_ >= gapMs)) {
			down_ = true;
			pressed_ = true;
			since_ = nowMs;
			--waiting_;
		}
		if (!down_ && waiting_ == 0 && pressed_ && nowMs - since_ >= gapMs) {
			pressed_ = false;  // long let go: the next shot's press comes at once
		}
		return down_;
	}
	void Forget() { *this = ShotKeys(); }
	// Down, or a shot waits for its press.
	bool Busy() const { return down_ || waiting_ != 0; }

private:
	UInt32 waiting_ = 0;
	bool down_ = false;
	bool pressed_ = false;  // a press was made and the gap after it is not over
	UInt32 since_ = 0;      // when the trigger last went down or came up
};

// A magazine seated: the rounds in the gun's magazine rose. The first count
// seen and a gun registered anew are a start, not a reload.
class ReloadWatch {
public:
	bool Step(const chasm::LinkGun* gun) {
		if (gun == nullptr) {
			known_ = false;
			return false;
		}
		const bool seated = known_ && GunIdentity(*gun) == generation_ && gun->rounds > rounds_;
		known_ = true;
		generation_ = GunIdentity(*gun);
		rounds_ = gun->rounds;
		return seated;
	}

private:
	bool known_ = false;
	UInt32 generation_ = 0;
	UInt32 rounds_ = 0;
};

inline UInt32 GunKeyBit(UInt32 key) { return 1u << (key - pad::kFirst); }

// The pad's keys the gun holds down in a tick, as bits like PadWish's: the
// right trigger for a shot, the right stick's press for a magazine seated.
// `gun`: null while the runtime has none in its world - everything is up.
class GunKeys {
public:
	UInt32 Update(const chasm::LinkGun* gun, UInt32 nowMs) {
		const UInt32 fresh = shots_.Step(gun);
		const bool seated = reload_.Step(gun);
		if (gun == nullptr) {
			trigger_.Forget();
			reloading_ = false;
			return 0;
		}
		if (seated) {
			reloading_ = true;
			reloadBegan_ = nowMs;
		}
		if (reloading_ && nowMs - reloadBegan_ >= kPulseMs) {
			reloading_ = false;
		}
		const bool pulled = trigger_.Update(fresh, nowMs, ShotDownMs(gun->kind), ShotGapMs(gun->kind));
		return (pulled ? GunKeyBit(pad::kRightTrigger) : 0) |
		       (reloading_ ? GunKeyBit(pad::kRightStick) : 0);
	}
	// The game's trigger is down for a shot, or a shot waits for its press.
	bool Busy() const { return trigger_.Busy(); }

private:
	ShotLedger shots_;
	ReloadWatch reload_;
	ShotKeys trigger_;
	bool reloading_ = false;
	UInt32 reloadBegan_ = 0;
};

// The gun's line as a pose in the plugin's tracking space, for the aim in
// the head's place (vr/GazeAim.h, GazeRotation): at the sight, looking along
// the barrel, level across - a gun held askew does not tilt the aim. False
// while no gun is in the hand (the framework says so with its line, READ:
// its mechanics.rs sets INT_WEAPON only for a gun held by its grip) or the
// line is no direction. The framework's space is the plugin's with z turned
// round (vr/ChasmSpace.h).
inline bool GunAimPose(const chasm::LinkHands& hands, Pose& out) {
	if ((hands.flags & chasm::kHandsWeapon) == 0) {
		return false;
	}
	const Vec3 along{hands.aimDir[0], hands.aimDir[1], -hands.aimDir[2]};
	const float length = std::sqrt(along.x * along.x + along.y * along.y + along.z * along.z);
	if (!(length > 1e-4f) || !std::isfinite(length)) {
		return false;
	}
	Pose pose;
	pose.back = along * (-1.0f / length);
	// Level across: at right angles to the room's up and to the line.
	Vec3 right{pose.back.z, 0.0f, -pose.back.x};
	const float across = std::sqrt(right.x * right.x + right.z * right.z);
	right = across > 1e-4f ? right * (1.0f / across) : Vec3{1.0f, 0.0f, 0.0f};
	pose.right = right;
	pose.up = {pose.back.y * right.z - pose.back.z * right.y, pose.back.z * right.x - pose.back.x * right.z,
	           pose.back.x * right.y - pose.back.y * right.x};
	pose.position = {hands.sightOrigin[0], hands.sightOrigin[1], -hands.sightOrigin[2]};
	out = pose;
	return true;
}

// The gun's line for the game through a shot. The runtime kicks the gun with
// the shot it counts; the game fires on the trigger's press the plugin gives
// it for that count - in the same tick at the earliest, with the line it is
// told then. From the count's rise until that trigger is up again the game is
// told the line of the tick before the rise: where the gun pointed when the
// shot broke.
class SteadyAim {
public:
	// `busy`: GunKeys::Busy as the last tick left it.
	Pose Step(const Pose& line, UInt32 shots, UInt32 generation, bool busy) {
		const bool same = known_ && generation == generation_;
		if (same && shots > shots_) {
			holding_ = true;
		} else if (!same || shots < shots_ || !busy) {
			holding_ = false;
		}
		known_ = true;
		generation_ = generation;
		shots_ = shots;
		if (!holding_) {
			before_ = line;
		}
		return before_;
	}
	bool Holding() const { return holding_; }
	void Forget() { *this = SteadyAim(); }

private:
	bool known_ = false;
	bool holding_ = false;
	UInt32 generation_ = 0;
	UInt32 shots_ = 0;
	Pose before_;
};

// How far from the head a gun in a hand can be, in metres. A sight further
// away is a tracking fault, not where the player aims from.
constexpr float kGunReach = 1.5f;

// Where the aim's trace of a tick starts (game/Sites.h, AimTrace): at the
// gun's sight while a gun aims, and at the view's place otherwise. The line
// from the view's place along the gun's direction runs beside the gun - what
// it strikes is not what the gun points at, and near things come between.
// `aim`, `head`: against the recenter reference, as the eyes' pictures are
// built (vr/VrMath.h, AxesInEngine); `base`, `baseYaw`: the view's place and
// heading the reference stands for.
inline game::Vector TraceStart(const game::Vector& base, float baseYaw, bool byGun, const Pose& aim, const Pose& head,
                               float unitsPerMetre) {
	if (!byGun || !(unitsPerMetre > 0.0f)) {
		return base;
	}
	const Vec3 from{aim.position.x - head.position.x, aim.position.y - head.position.y, aim.position.z - head.position.z};
	const float away = std::sqrt(from.x * from.x + from.y * from.y + from.z * from.z);
	if (!(away <= kGunReach)) {  // also: not a number
		return base;
	}
	return AxesInEngine(aim, base, baseYaw, unitsPerMetre).location;
}

// How far a point lies from a line through `start` along `direction` (any
// length; none: from the start). For the log.
inline float DistanceFromLine(const game::Vector& point, const game::Vector& start, const game::Vector& direction) {
	const game::Vector to{point.x - start.x, point.y - start.y, point.z - start.z};
	const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
	const float whole = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
	if (!(length > 1e-6f)) {
		return whole;
	}
	const float along = (to.x * direction.x + to.y * direction.y + to.z * direction.z) / length;
	const float square = whole * whole - along * along;
	return square > 0.0f ? std::sqrt(square) : 0.0f;
}

}  // namespace blvr::vr
