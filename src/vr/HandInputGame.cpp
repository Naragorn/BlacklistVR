#include "vr/HandInputGame.h"

#include <cmath>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "game/EngineLayout.h"
#include "vr/Armoury.h"
#include "vr/FigureMoveGame.h"
#include "vr/GameAmmoGame.h"
#include "vr/GazeHooks.h"
#include "vr/GogglesGestureGame.h"
#include "vr/HandGun.h"
#include "vr/HandInput.h"
#include "vr/LeanCoverGame.h"
#include "vr/MenuPointer.h"
#include "vr/PunchGame.h"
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
MenuPointer g_pointer;
WeaponSwap g_swap;
GameArmoury g_armoury;  // the game's weapons as the tick's start read them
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

// Each of the runtime's presses, by the action's number (vr/HandInput.h,
// act): also those the game has no key for - a gesture the runtime saw is in
// the log even where nothing follows from it.
UInt16 g_pressesSeen[act::kCount] = {};
UInt32 g_pressesSaid = 0;

void SayPresses(const chasm::LinkHands* hands) {
	for (int action = 0; action < act::kCount; ++action) {
		const UInt16 count = hands != nullptr ? hands->presses[action] : g_pressesSeen[action];
		if (count != g_pressesSeen[action] && g_pressesSaid < kKeysSaid) {
			++g_pressesSaid;
			BLVR_LOG("Hands: the runtime counts %u press(es) of action %d (the game's key %02Xh)", count, action, KeyOf(action));
		}
		g_pressesSeen[action] = count;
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
	static UInt32 s_where = 0, s_shots = 0, s_rounds = 0, s_said = 0, s_kind = 0;
	if ((gun != nullptr) != s_there || (gun != nullptr && gun->kind != s_kind)) {
		s_there = gun != nullptr;
		s_kind = gun != nullptr ? gun->kind : 0;
		s_where = ~0u;
		s_shots = gun != nullptr ? gun->shots : 0;
		s_rounds = gun != nullptr ? gun->rounds : 0;
		s_live = gun != nullptr && (gun->chambered & chasm::kChamberLive) != 0;
		BLVR_LOG(!s_there ? "Gun: the runtime has no gun of the game's"
		         : s_kind == chasm::kGunRifle ? "Gun: the one told of now is the game's long gun"
		                                      : "Gun: the one told of now is the game's pistol");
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

// The game's weapons for the runtime's guns, at the tick's start: which guns
// it carries, and each one's rounds (vr/GameAmmoGame.h).
void TellArmoury(void* figure) {
	g_armoury = GameArmouryNow(figure);
	const Loadout& loadout = g_armoury.loadout;
	RuntimeGunsCarried(GunsCarried(g_armoury.read, loadout.Weapon(kCategoryPistol) != 0, loadout.Weapon(kCategoryLong) != 0));
	RuntimeGunAmmo(chasm::kGunPistol, g_armoury.pistol);
	RuntimeGunAmmo(chasm::kGunRifle, g_armoury.longGun);
	RuntimeGunFire(chasm::kGunPistol, g_armoury.pistolFire);
	RuntimeGunFire(chasm::kGunRifle, g_armoury.longGunFire);
}

// The category of the game's weapon in the hand; the inventory not read, the
// gun in the hand's own - nothing is asked of the game then, as before.
int GameCategory(int held) { return g_armoury.read ? g_armoury.loadout.inHand : held; }

// The runtime's gun a hand holds (vr/Armoury.h, GunInHand), read now.
UInt32 HeldGun(chasm::LinkGun& out) {
	chasm::LinkGun pistol, longGun;
	const bool havePistol = RuntimeGun(chasm::kGunPistol, pistol);
	const bool haveLong = RuntimeGun(chasm::kGunRifle, longGun);
	const UInt32 held = GunInHand(havePistol ? &pistol : nullptr, haveLong ? &longGun : nullptr);
	if (held != chasm::kGunNone) {
		out = held == chasm::kGunPistol ? pistol : longGun;
	} else if (havePistol || haveLong) {
		out = havePistol ? pistol : longGun;  // for the log: where it hangs
	}
	return held;
}

// The gun in the hand when it is the game's weapon; the game is asked for it
// where it holds another (vr/Armoury.h, WeaponSwap). `shown`: the gun for the
// log, held or not.
bool LiveGun(void* figure, UInt32 nowMs, chasm::LinkGun& out, bool& shown) {
	chasm::LinkGun gun;
	gun.kind = chasm::kGunNone;
	const UInt32 held = HeldGun(gun);
	shown = gun.kind != chasm::kGunNone;
	const int game = GameCategory(CategoryOf(held));
	const SwapStep step = g_swap.Step(CategoryOf(held), game, nowMs);
	static UInt32 s_said = 0;
	if (step.ask != kCategoryNone && s_said < 60) {
		++s_said;
		const bool asked = RequestWeapon(figure, step.ask);
		BLVR_LOG("Weapons: the hand holds the %s, the game the slot %d's - %s", held == chasm::kGunPistol ? "pistol" : "long gun", game,
		         asked ? "the game is asked for it; its shots wait for the swap" : "the game's request is not found");
	} else if (step.ask != kCategoryNone) {
		RequestWeapon(figure, step.ask);
	}
	if (step.gaveUp) {
		BLVR_LOG("Weapons: the game did not take the %s after %u asks - the hand's shots go nowhere until it does",
		         held == chasm::kGunPistol ? "pistol" : "long gun", kSwapAsksMost);
	}
	out = gun;
	return step.live;
}

// Whether a window of the game's is in front (for the log).
bool GameWindowInFront() {
	DWORD process = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &process);
	return process == GetCurrentProcessId();
}

// The laser on the menu's panel: the game's cursor put there, its button
// pressed with the laser's trigger (vr/MenuPointer.h). The log says where the
// pointing begins and ends and each click, with what the game's mapping of
// the cursor goes by (the viewport's size), the first hundred times.
void PointMenu(void* viewport, const chasm::LinkHands* hands) {
	PixelRect part;
	const PointerWish wish = g_pointer.Update(hands, RuntimeMenuPart(part) ? part : PixelRect{});
	static bool s_placing = false;
	static float s_wrote[2] = {0.0f, 0.0f};
	static UInt32 s_said = 0, s_moved = 0;
	// Whether the game moved the cursor since the tick before (its window
	// procedure on a move of the system's mouse; not measured that nothing
	// else does): the first few times, for the log.
	if (wish.place && s_placing && viewport != nullptr && s_moved < 10 &&
	    (Field<float>(viewport, game::kViewportCursorX) != s_wrote[0] || Field<float>(viewport, game::kViewportCursorY) != s_wrote[1])) {
		++s_moved;
		BLVR_LOG("Menu: the game's cursor stood at (%.0f %.0f), not where it was put (%.0f %.0f)", Field<float>(viewport, game::kViewportCursorX),
		         Field<float>(viewport, game::kViewportCursorY), s_wrote[0], s_wrote[1]);
	}
	if (wish.place && viewport != nullptr) {
		Field<float>(viewport, game::kViewportCursorX) = wish.x;
		Field<float>(viewport, game::kViewportCursorY) = wish.y;
		s_wrote[0] = wish.x;
		s_wrote[1] = wish.y;
	}
	if (wish.click != 0) {
		GiveKey(viewport, kMouseLeft, wish.click > 0);
	}
	if ((wish.place != s_placing || wish.click != 0) && s_said < 100 && viewport != nullptr) {
		++s_said;
		const char* what = wish.click > 0 ? "the button goes down" : wish.click < 0 ? "the button comes up" : wish.place ? "the laser points at the menu" : "the laser leaves the menu";
		// The menus' hover asks whether the game's window is in front (READ:
		// 0x0191FDB0); the harness's desktop may not let it be.
		BLVR_LOG("Menu: %s, the cursor at (%.0f %.0f) - the menu's part of the frame %ux%u at (%u %u), the viewport %dx%d; the window in front is %s",
		         what, wish.x, wish.y, part.width, part.height, part.x, part.y, Field<int>(viewport, game::kViewportSizeX),
		         Field<int>(viewport, game::kViewportSizeY), GameWindowInFront() ? "the game's" : "another");
	}
	s_placing = wish.place;
}

}  // namespace

void InstallHandInput(const game::GameImage& image, const game::SiteTable& sites) {
	InstallGameAmmo(image, sites);
	InstallFigureMove(image);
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
	// What the figure is doing, in the log (vr/FigureMoveGame.h).
	FigureMoveNow(figure);
	if (given) {
		// Before the guns' states are read: the runtime's guns hold the
		// rounds of the game's weapons (vr/GameAmmoGame.h).
		TellArmoury(figure);
	}
	const DWORD now = GetTickCount();
	const float seconds = g_lastTick != 0 ? static_cast<float>(now - g_lastTick) / 1000.0f : 0.0f;
	g_lastTick = now;
	SayPresses(given ? &hands : nullptr);
	PadWish wish = g_keys.Update(given ? &hands : nullptr, headRight, now);
	if (given && LeanCoverPressing()) {
		wish.down |= 1u << (pad::kB - pad::kFirst);  // leaning on a wall (vr/LeanCoverGame.h)
	}
	if (given && GogglesPressing()) {
		wish.down |= 1u << (pad::kUp - pad::kFirst);  // the goggles by hand (vr/GogglesGestureGame.h)
	}
	// A strike at a guard knocks it out without the takedown
	// (vr/PunchGame.h): the takedown button's pulse is then held back.
	static bool s_counted = false;
	static UInt16 s_strikes = 0;
	static DWORD s_noTakedownUntil = 0;
	if (given && PunchWanted() && s_counted && hands.presses[act::kMelee] != s_strikes && PunchKnockOut(figure)) {
		s_noTakedownUntil = now + 400;
	}
	if (given) {
		s_counted = true;
		s_strikes = hands.presses[act::kMelee];
	}
	if (static_cast<LONG>(s_noTakedownUntil - now) > 0) {
		wish.down &= ~(1u << (pad::kX - pad::kFirst));
	}
	// The gun in the hand: a shot the runtime counts is the game's trigger,
	// a magazine seated its reload (vr/HandGun.h).
	chasm::LinkGun gun;
	bool shown = false;
	const bool armed = given && LiveGun(figure, now, gun, shown);
	wish.down |= g_gun.Update(armed ? &gun : nullptr, now);
	SayGun(given && shown ? &gun : nullptr);
	KeyChange changes[pad::kCount];
	const UInt32 count = KeyChanges(g_last.down, wish.down, changes);
	for (UInt32 i = 0; i < count; ++i) {
		GiveKey(viewport, changes[i].key, changes[i].down);
	}
	SayKeys(changes, count);
	GiveAxes(viewport, wish, seconds > 0.1f ? 0.1f : seconds);
	SayWalk(wish, figure);
	PointMenu(viewport, given ? &hands : nullptr);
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
	pose = HeldGun(gun) != chasm::kGunNone ? g_steady.Step(line, gun.shots, GunIdentity(gun), g_gun.Busy()) : line;
	SaySteady(g_steady.Holding(), pose, line);
	return true;
}

bool GunShotNow() { return g_steady.Holding(); }

bool GameWeaponGun(chasm::LinkGun& gun) {
	const UInt32 kind = GunKindOf(GameCategory(kCategoryPistol));
	return kind != chasm::kGunNone && RuntimeGun(kind, gun);
}

bool HandsKeepDown(int key, int action) {
	return KeepsDown(g_last.down, key, action, game::kInputActionRelease) ||
	       g_pointer.KeepsDown(static_cast<UInt32>(key), action, game::kInputActionRelease);
}

}  // namespace blvr::vr
