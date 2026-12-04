#pragma once

#include <cstring>

#include "core/Types.h"
#include "game/EngineLayout.h"

namespace blvr::vr {

// What the Chasms VR Framework's runtime is told of the game's ammunition
// (blvr_chasm_gun_ammo, chasm/src/gun.rs): the rounds in the game's magazine,
// whether the game counts one more in the chamber, those in reserve, and what
// a full magazine holds. The runtime's pistol then holds what the game's
// does, and a magazine from its pouch what the game's reload would leave in
// the magazine.
//
// What was read is taken only where it looks like a gun's counts: a magazine
// of 1 to kAmmoMostInMagazine rounds holding no more than that, a reserve
// below kAmmoMostInReserve. Else the runtime hears "not known now" - a
// capacity of 0 - and keeps what it was told last.
//
// Pure; tests/GameAmmoTest.cpp.

constexpr SInt32 kAmmoMostInMagazine = 200;
constexpr SInt32 kAmmoMostInReserve = 10000;

struct AmmoCounts {
	UInt32 magazine = 0;
	bool chambered = false;
	UInt32 reserve = 0;
	UInt32 capacity = 0;  // 0: not known now
};

inline AmmoCounts AmmoToTell(bool read, SInt32 magazine, bool chambered, SInt32 reserve, SInt32 capacity) {
	if (!read || capacity < 1 || capacity > kAmmoMostInMagazine || magazine < 0 || magazine > capacity || reserve < 0 ||
	    reserve >= kAmmoMostInReserve) {
		return {};
	}
	return {static_cast<UInt32>(magazine), chambered, static_cast<UInt32>(reserve), static_cast<UInt32>(capacity)};
}

// The ammunition of the weapon in the pawn's hand as the game keeps it
// (game/EngineLayout.h, kWeaponAmmo), read the way the game's own getters
// read it (0x00E005F0, 0x00E07F80): the holder's entry of the loaded kind.
struct AmmoHeld {
	bool read = false;
	UInt32 weapon = 0;
	UInt32 holder = 0;
	SInt32 magazine = 0;     // the entry's count of the rounds in the magazine
	SInt32 reserve = 0;
	bool chambered = false;  // the holder's flag bit 5 (kAmmoFlagChambered)
};

// More entries than this is no holder's: the crossbow, with the most kinds of
// ammunition, has a handful.
constexpr UInt32 kAmmoMostKinds = 16;

// `Memory`: bool Word(address, UInt32&), false where nothing can be read (as
// for vr/FigureHide.h). Nothing read where the game would find no entry - no
// weapon in the hand, no holder, no kind loaded, no entry of its key - or
// where a word on the way cannot be read, and where the holder's weapon is
// not the one in the hand: then it is no holder of that weapon's.
template <class Memory>
AmmoHeld AmmoOfWeapon(const Memory& memory, UInt32 weapon);

template <class Memory>
AmmoHeld AmmoInHand(const Memory& memory, UInt32 pawn) {
	UInt32 weapon = 0;
	if (pawn == 0 || !memory.Word(pawn + game::kPawnItemInHand, weapon)) {
		return {};
	}
	return AmmoOfWeapon(memory, weapon);
}

// The same for any weapon the pawn carries: each keeps its rounds in its own
// holder (READ: the getters take the weapon, not the hand).
template <class Memory>
AmmoHeld AmmoOfWeapon(const Memory& memory, UInt32 weapon) {
	AmmoHeld held;
	UInt32 holder = 0, back = 0, kind = 0, key = 0, entries = 0, count = 0, flags = 0;
	if (weapon == 0 || !memory.Word(weapon + game::kWeaponAmmo, holder) || holder == 0 || !memory.Word(holder + game::kAmmoWeapon, back) ||
	    back != weapon || !memory.Word(holder + game::kAmmoLoaded, kind) || kind == 0 ||
	    !memory.Word(kind + game::kAmmoKindKey, key) || !memory.Word(holder + game::kAmmoEntries, entries) || entries == 0 ||
	    !memory.Word(holder + game::kAmmoEntryCount, count) || count == 0 || count > kAmmoMostKinds ||
	    !memory.Word(holder + game::kAmmoFlags, flags)) {
		return held;
	}
	for (UInt32 i = 0; i < count; ++i) {
		const UInt32 entry = entries + i * game::kAmmoEntrySize;
		UInt32 entryKey = 0, magazine = 0, reserve = 0;
		if (!memory.Word(entry, entryKey)) {
			return held;
		}
		if (entryKey != key) {
			continue;
		}
		if (!memory.Word(entry + game::kAmmoEntryMagazine, magazine) ||
		    !memory.Word(entry + game::kAmmoEntryReserve, reserve)) {
			return held;
		}
		held.read = true;
		held.weapon = weapon;
		held.holder = holder;
		held.magazine = static_cast<SInt32>(magazine);
		held.reserve = static_cast<SInt32>(reserve);
		held.chambered = (flags & game::kAmmoFlagChambered) != 0;
		return held;
	}
	return held;
}

// The weapons the pawn carries, by the game's category (vr/Armoury.h): the
// inventory's slot of category n is its weapons' entry n - 1
// (game/EngineLayout.h, kInventoryWeapons; READ: the getter 0x00D157E0 reads
// +4Ch + n * 4). And the category of the weapon in the pawn's hand: the slot
// that holds it (0: no weapon, or one of no slot). False where the inventory
// cannot be read.
struct Loadout {
	UInt32 weapons[game::kInventoryWeaponCount] = {};
	int inHand = 0;
	UInt32 Weapon(int category) const {
		return category >= 1 && category <= static_cast<int>(game::kInventoryWeaponCount) ? weapons[category - 1] : 0;
	}
};

template <class Memory>
bool LoadoutOf(const Memory& memory, UInt32 pawn, Loadout& out) {
	out = {};
	UInt32 inventory = 0, inHand = 0;
	if (pawn == 0 || !memory.Word(pawn + game::kPawnInventory, inventory) || inventory == 0 ||
	    !memory.Word(pawn + game::kPawnItemInHand, inHand)) {
		return false;
	}
	for (UInt32 i = 0; i < game::kInventoryWeaponCount; ++i) {
		if (!memory.Word(inventory + game::kInventoryWeapons + i * 4, out.weapons[i])) {
			out = {};
			return false;
		}
		if (inHand != 0 && out.weapons[i] == inHand) {
			out.inHand = static_cast<int>(i) + 1;
		}
	}
	return true;
}

// How a weapon fires (game/EngineLayout.h, kAmmoFireMode): its holder's mode
// and the time between its rounds. Nothing read where a word on the way
// cannot be.
struct FireHeld {
	bool read = false;
	int mode = 0;
	float shotSeconds = 0.0f;
};

template <class Memory>
FireHeld FireOf(const Memory& memory, UInt32 holder) {
	FireHeld fire;
	UInt32 mode = 0, data = 0, shot = 0;
	if (holder == 0 || !memory.Word(holder + game::kAmmoFireMode, mode) || !memory.Word(holder + game::kAmmoData, data) || data == 0 ||
	    !memory.Word(data + game::kAmmoDataShotTime, shot)) {
		return fire;
	}
	fire.read = true;
	fire.mode = static_cast<int>(mode & 0xFF);
	static_assert(sizeof(float) == sizeof(UInt32), "a float is a word");
	std::memcpy(&fire.shotSeconds, &shot, sizeof(shot));
	return fire;
}

// What the runtime is told of it: whether the gun fires on while its trigger
// is held (mode 2; a burst is a pull for now), and how fast. Not known where
// nothing was read or the time between rounds is no gun's (20 ms to 2 s).
struct FireTold {
	bool known = false;
	bool automatic = false;
	float roundsPerSecond = 0.0f;
};

inline FireTold FireToTell(const FireHeld& fire) {
	if (!fire.read || !(fire.shotSeconds >= 0.02f && fire.shotSeconds <= 2.0f)) {
		return {};
	}
	return {true, fire.mode == 2, 1.0f / fire.shotSeconds};
}

// What the runtime is told of what was read, with the clip size the game
// gave for the holder (game/Sites.h, ClipSize; 0: none).
inline AmmoCounts AmmoOf(const AmmoHeld& held, SInt32 capacity) {
	return AmmoToTell(held.read, held.magazine, held.chambered, held.reserve, capacity);
}

}  // namespace blvr::vr
