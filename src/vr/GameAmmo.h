#pragma once

#include "core/Types.h"

namespace blvr::vr {

// What the Chasms VR Framework's runtime is told of the game's ammunition
// (blvr_chasm_gun_ammo, chasm/src/gun.rs): the rounds in the game's gun, the
// chambered one among them, those in reserve, and what a full magazine holds.
// The runtime's pistol then holds what the game's does, and a magazine from
// its pouch what the game's reload would load.
//
// What was read is taken only where it looks like a gun's counts: a magazine
// of 1 to kAmmoMostInMagazine rounds, the gun holding no more than a full
// magazine and one in the chamber, a reserve below kAmmoMostInReserve. Else
// the runtime hears "not known now" - a capacity of 0 - and keeps what it was
// told last.
//
// Pure; tests/GameAmmoTest.cpp.

constexpr SInt32 kAmmoMostInMagazine = 200;
constexpr SInt32 kAmmoMostInReserve = 10000;

struct AmmoCounts {
	UInt32 clip = 0;
	UInt32 reserve = 0;
	UInt32 capacity = 0;  // 0: not known now
};

inline AmmoCounts AmmoToTell(bool read, SInt32 clip, SInt32 reserve, SInt32 capacity) {
	if (!read || capacity < 1 || capacity > kAmmoMostInMagazine || clip < 0 || clip > capacity + 1 || reserve < 0 ||
	    reserve >= kAmmoMostInReserve) {
		return {};
	}
	return {static_cast<UInt32>(clip), static_cast<UInt32>(reserve), static_cast<UInt32>(capacity)};
}

}  // namespace blvr::vr
