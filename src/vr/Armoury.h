#pragma once

#include "core/Types.h"
#include "vr/ChasmLink.h"

namespace blvr::vr {

// Which of the runtime's guns is the game's weapon, and when the game is
// asked to take another. Pure decisions; the caller is vr/HandInputGame.cpp.
//
// In first person the runtime's hands have a gun of their own for each of the
// game's weapons it knows: the pistol in the right hip holster, the long gun
// over the right shoulder (chasm/src/gun.rs). The framework switches weapons
// by what a hand draws from its holster - in its own body's mode the stick's
// flick is no "next weapon" (READ: its mechanics.rs, "Guns are in your hands
// and holsters"). So the game follows the hand: when the hand holds a gun the
// game does not, the game is asked for that weapon.
//
// The game's weapons by their category (READ, 2026-12-04, the decompiles of
// the DirectX 11 executable): the inventory's slots +50h, +54h, +58h are the
// categories 1 (the two-handed, the engine's "Alternate"), 2 (the pistol,
// "Primary") and 3 (the special weapon), as EquipAlternate, EquipPrimary and
// EquipSpecial name them; MEASURED: the pistol in the second slot (runs
// win-chasm-weapon-hand). The game is asked by its own request
// (game/Sites.h, RequestWeapon): it refuses quietly where the weapon cannot
// be taken (an empty slot, hanging from a ledge), and the swap takes the
// game's animation.

constexpr int kCategoryNone = 0;
constexpr int kCategoryLong = 1;
constexpr int kCategoryPistol = 2;

inline int CategoryOf(UInt32 gunKind) {
	return gunKind == chasm::kGunPistol ? kCategoryPistol : gunKind == chasm::kGunRifle ? kCategoryLong : kCategoryNone;
}

inline UInt32 GunKindOf(int category) {
	return category == kCategoryPistol ? chasm::kGunPistol : category == kCategoryLong ? chasm::kGunRifle : chasm::kGunNone;
}

// The runtime's guns the game carries a weapon for (chasm::kGun* bits). The
// inventory not read: the pistol alone, as before there were two.
inline UInt32 GunsCarried(bool read, bool pistol, bool longGun) {
	if (!read) {
		return chasm::kGunPistol;
	}
	return (pistol ? chasm::kGunPistol : 0u) | (longGun ? chasm::kGunRifle : 0u);
}

// The gun a hand holds, of the two the runtime has (null: none of that kind
// now): the one in the right hand - the firing hand - before one in the left.
inline UInt32 GunInHand(const chasm::LinkGun* pistol, const chasm::LinkGun* longGun) {
	const auto in = [](const chasm::LinkGun* gun, UInt32 hand) { return gun != nullptr && (gun->flags & hand) != 0; };
	if (in(longGun, chasm::kGunHeldRight)) {
		return chasm::kGunRifle;
	}
	if (in(pistol, chasm::kGunHeldRight)) {
		return chasm::kGunPistol;
	}
	if (in(longGun, chasm::kGunHeldLeft)) {
		return chasm::kGunRifle;
	}
	if (in(pistol, chasm::kGunHeldLeft)) {
		return chasm::kGunPistol;
	}
	return chasm::kGunNone;
}

// How often the game is asked again while it does not swap, and how often in
// all: a swap takes the game's animation (not measured; the pistol's draw in
// third person is under a second, seen in the captures of win-chasm-hands).
constexpr UInt32 kSwapAskAgainMs = 600;
constexpr UInt32 kSwapAsksMost = 5;

struct SwapStep {
	bool live = false;    // the gun in the hand is the game's weapon: its shots and reloads are the game's
	int ask = kCategoryNone;  // ask the game for this weapon now
	bool gaveUp = false;  // the game did not swap after kSwapAsksMost asks (once, for the log)
};

class WeaponSwap {
public:
	// `held`: the category of the gun in a hand (kCategoryNone: none).
	// `game`: the category of the game's weapon in the hand (none: no weapon,
	// or not read). `nowMs`: any clock that only wraps.
	SwapStep Step(int held, int game, UInt32 nowMs) {
		SwapStep step;
		if (held == kCategoryNone || held == game) {
			step.live = held != kCategoryNone;
			asking_ = kCategoryNone;
			asks_ = 0;
			return step;
		}
		if (asking_ != held) {
			asking_ = held;
			asks_ = 1;
			since_ = nowMs;
			step.ask = held;
		} else if (asks_ < kSwapAsksMost && nowMs - since_ >= kSwapAskAgainMs) {
			++asks_;
			since_ = nowMs;
			step.ask = held;
		} else if (asks_ == kSwapAsksMost && nowMs - since_ >= kSwapAskAgainMs) {
			++asks_;
			step.gaveUp = true;
		}
		return step;
	}
	int Asking() const { return asking_; }

private:
	int asking_ = kCategoryNone;
	UInt32 asks_ = 0;
	UInt32 since_ = 0;
};

}  // namespace blvr::vr
