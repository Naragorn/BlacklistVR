#include "vr/HandInputGame.h"

#include <cmath>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "game/EngineLayout.h"
#include "vr/GameAmmoGame.h"
#include "vr/GazeHooks.h"
#include "vr/HandGun.h"
#include "vr/HandInput.h"
#include "vr/Runtime.h"

namespace blvr::vr {

namespace {

using game::Field;
using game::Vector;

// thiscall on the viewport, ret 10h (game/Sites.h, JoyAxis).
using JoyAxisFn = void(__thiscall*)(void* viewport, void* input, int key, float value, float seconds);
JoyAxisFn g_joyAxis = nullptr;

HandKeys g_keys;
GunKeys g_gun;
SteadyAim g_steady;
TurnLedger g_turn;
PadWish g_last;
DWORD g_lastTick = 0;

// The log's account: every key the first two hundred times, every walk and
// every turn - enough for a run to show what reached the game. A shot is two
// lines: at 60 the reload script's last reload was past the end (run
// chasm-linux-hand-reload of 20:01, 37 shots).
constexpr UInt32 kKeysSaid = 200;
UInt32 g_keysSaid = 0;
bool g_walking = false;
Vector g_walkFrom{};
DWORD g_walkBegan = 0;

void SayKeys(const KeyChange* changes, UInt32 count) {
	for (UInt32 i = 0; i < count && g_keysSaid < kKeysSaid; ++i, ++g_keysSaid) {
		BLVR_LOG("Hands: the pad's key %02Xh %s", changes[i].key, changes[i].down ? "goes down" : "comes up");
	}
}

// Where a walk began and how far the figure came by its end.
void SayWalk(const PadWish& wish, void* figure) {
	const bool walking = wish.strafe != 0.0f || wish.forward != 0.0f;
	if (walking == g_walking) {
		return;
	}
	g_walking = walking;
	const Vector place = figure != nullptr ? Field<Vector>(figure, game::kActorLocation) : Vector{};
	if (walking) {
		g_walkFrom = place;
		g_walkBegan = GetTickCount();
		BLVR_LOG("Hands: the stick is pushed - to the game's left stick %.2f to the right, %.2f forward", wish.strafe, wish.forward);
		return;
	}
	// The way it went as the engine's yaw has it: 0 along x, a quarter turn
	// (16384) along y.
	const float dx = place.x - g_walkFrom.x, dy = place.y - g_walkFrom.y;
	const int heading = static_cast<int>(std::lround(std::atan2(dy, dx) * (65536.0f / 6.28318531f))) & 0xFFFF;
	BLVR_LOG("Hands: the stick is let go after %.1f s - the figure%s came %.0f of the engine's units over the ground, heading %d",
	         (GetTickCount() - g_walkBegan) / 1000.0f, figure != nullptr ? "" : " (not known here)", std::sqrt(dx * dx + dy * dy),
	         heading);
}

// The gun's account in the log: when the runtime has it, where it is, and
// every shot it counts, magazine and chamber (the first few dozen).
void SayGun(const chasm::LinkGun* gun) {
	static bool s_there = false, s_live = false;
	static UInt32 s_where = 0, s_shots = 0, s_rounds = 0, s_said = 0;
	if ((gun != nullptr) != s_there) {
		s_there = gun != nullptr;
		s_where = ~0u;
		s_shots = gun != nullptr ? gun->shots : 0;
		s_rounds = gun != nullptr ? gun->rounds : 0;
		s_live = gun != nullptr && (gun->chambered & chasm::kChamberLive) != 0;
		BLVR_LOG(s_there ? "Gun: the runtime has the game's pistol in its world" : "Gun: the runtime has no gun of the game's");
	}
	if (gun == nullptr) {
		return;
	}
	const bool live = (gun->chambered & chasm::kChamberLive) != 0;
	const UInt32 where = gun->flags & (chasm::kGunHeldLeft | chasm::kGunHeldRight | chasm::kGunHolstered);
	if (where != s_where) {
		s_where = where;
		BLVR_LOG("Gun: %s (registration %u, %u round(s) in its magazine%s)",
		         (where & chasm::kGunHeldRight) != 0  ? "in the right hand"
		         : (where & chasm::kGunHeldLeft) != 0 ? "in the left hand"
		         : (where & chasm::kGunHolstered) != 0 ? "in its holster"
		                                              : "in no hand and no holster",
		         gun->generation, gun->rounds, live ? " and one in the chamber" : "");
	}
	if ((gun->shots != s_shots || gun->rounds != s_rounds || live != s_live) && s_said < 60) {
		++s_said;
		BLVR_LOG("Gun: the runtime counts %u shot(s), %u round(s) in the magazine%s (before: %u, %u%s)", gun->shots, gun->rounds,
		         live ? " and one in the chamber" : "", s_shots, s_rounds, s_live ? " and one" : "");
	}
	s_shots = gun->shots;
	s_rounds = gun->rounds;
	s_live = live;
}

// The left stick's axes and the triggers', as the game's input update hands a
// pad's on: every tick while pushed, and its rest once.
void GiveAxes(void* viewport, const PadWish& wish, float seconds) {
	void* input = Field<void*>(viewport, game::kViewportInput);
	if (g_joyAxis == nullptr || input == nullptr) {
		return;
	}
	const auto give = [&](UInt32 key, float now, float last) {
		if (AxisGoes(now, last)) {
			g_joyAxis(viewport, input, static_cast<int>(key), now, seconds);
		}
	};
	give(pad::kLeftStickX, wish.strafe, g_last.strafe);
	give(pad::kLeftStickY, wish.forward, g_last.forward);
	give(pad::kLeftTriggerAxis, TriggerAxis(wish.down, pad::kLeftTrigger), TriggerAxis(g_last.down, pad::kLeftTrigger));
	give(pad::kRightTriggerAxis, TriggerAxis(wish.down, pad::kRightTrigger), TriggerAxis(g_last.down, pad::kRightTrigger));
}

}  // namespace

void InstallHandInput(const game::SiteTable& sites) {
	g_joyAxis = reinterpret_cast<JoyAxisFn>(sites.Get(game::Site::JoyAxis));
	if (g_joyAxis == nullptr) {
		BLVR_LOG("Hands: the game's stick input is not found - the runtime's stick will not walk the figure");
	}
}

SInt32 HandInputAtTickStart(void* viewport, float headRight, void* figure) {
	chasm::LinkHands hands;
	float turnTotal = 0.0f;
	const bool given = RuntimeHands(hands, turnTotal);
	static bool s_given = false;
	if (given != s_given) {
		s_given = given;
		BLVR_LOG(given ? "Hands: the runtime says what the player's hands ask for - it goes to the game as a gamepad's input"
		               : "Hands: the runtime gives no hands - nothing of them reaches the game");
	}
	if (given) {
		// Before the gun's state is read: the runtime's pistol holds the
		// rounds of the game's weapon in the hand (vr/GameAmmoGame.h).
		RuntimeGunAmmo(GameAmmoNow(figure));
	}
	const DWORD now = GetTickCount();
	const float seconds = g_lastTick != 0 ? static_cast<float>(now - g_lastTick) / 1000.0f : 0.0f;
	g_lastTick = now;
	PadWish wish = g_keys.Update(given ? &hands : nullptr, headRight, now);
	// The gun in the hand: a shot the runtime counts is the game's trigger,
	// a magazine seated its reload (vr/HandGun.h).
	chasm::LinkGun gun;
	const bool armed = given && RuntimeGun(gun);
	wish.down |= g_gun.Update(armed ? &gun : nullptr, now);
	SayGun(armed ? &gun : nullptr);
	KeyChange changes[pad::kCount];
	const UInt32 count = KeyChanges(g_last.down, wish.down, changes);
	for (UInt32 i = 0; i < count; ++i) {
		GiveKey(viewport, changes[i].key, changes[i].down);
	}
	SayKeys(changes, count);
	GiveAxes(viewport, wish, seconds > 0.1f ? 0.1f : seconds);
	SayWalk(wish, figure);
	g_last = wish;
	if (!given) {
		g_turn.Forget();
		return 0;
	}
	const SInt32 turn = g_turn.Step(turnTotal);
	NoteTurnApplied(g_turn.Applied());
	return turn;
}

namespace {

// How far a line points upwards, in degrees.
float DegreesUp(const Pose& line) { return std::asin(-line.back.y) * 57.29578f; }

// What keeping the line through a shot does, in the log: the line kept and
// the runtime's own when a shot is counted, and the runtime's own when the
// kept one is let go (the first dozen shots).
void SaySteady(bool holding, const Pose& kept, const Pose& own) {
	static bool s_holding = false;
	static UInt32 s_said = 0, s_began = 0;
	if (holding == s_holding) {
		return;
	}
	s_holding = holding;
	if (s_said >= 24) {
		return;
	}
	++s_said;
	if (holding) {
		s_began = GetTickCount();
		BLVR_LOG("Gun: a shot - the game is told the gun's line of before it, %.2f degrees up; the runtime's is at %.2f now", DegreesUp(kept),
		         DegreesUp(own));
	} else {
		BLVR_LOG("Gun: the game's trigger is up after %u ms - the gun's line as it is again, %.2f degrees up", GetTickCount() - s_began,
		         DegreesUp(own));
	}
}

}  // namespace

bool GunAimNow(Pose& pose) {
	chasm::LinkHands hands;
	float turnTotal = 0.0f;
	Pose line;
	if (!RuntimeHands(hands, turnTotal) || !GunAimPose(hands, line)) {
		g_steady.Forget();
		SaySteady(false, line, line);
		return false;
	}
	// Through a shot the line of before it (vr/HandGun.h, SteadyAim). Without
	// the gun's own state there is no count to go by: the line as it is.
	chasm::LinkGun gun;
	pose = RuntimeGun(gun) ? g_steady.Step(line, gun.shots, gun.generation, g_gun.Busy()) : line;
	SaySteady(g_steady.Holding(), pose, line);
	return true;
}

bool GunShotNow() { return g_steady.Holding(); }

bool HandsKeepDown(int key, int action) { return KeepsDown(g_last.down, key, action, game::kInputActionRelease); }

}  // namespace blvr::vr
