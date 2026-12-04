#pragma once

#include "game/GameImage.h"
#include "game/Sites.h"
#include "vr/GameAmmo.h"

namespace blvr::vr {

// The game's weapons for the guns of the framework's runtime (vr/GameAmmo.h
// and vr/Armoury.h have the decisions): which weapons the player carries and
// which is in the hand, the counts of the pistol and of the long gun, and
// the rounds a full magazine of each holds, asked of the game (game/Sites.h,
// ClipSize). Only with that runtime (vr/HandInputGame.cpp asks): without it
// nothing here reads or calls anything.

void InstallGameAmmo(const game::GameImage& image, const game::SiteTable& sites);

struct GameArmoury {
	bool read = false;  // the loadout was read
	Loadout loadout;
	AmmoCounts pistol;   // "not known now" (a capacity of 0) where nothing is read
	AmmoCounts longGun;
	FireTold pistolFire;  // how each fires; not known where nothing is read
	FireTold longGunFire;
};

// At the tick's start, on the game's thread. `figure`: the player's figure or
// null. The log says what is read whenever it changes (the first few dozen
// times).
GameArmoury GameArmouryNow(void* figure);

// Asks the game to take the weapon of a category (game/Sites.h,
// RequestWeapon). False where the request is not found or there is no figure.
bool RequestWeapon(void* figure, int category);

}  // namespace blvr::vr
