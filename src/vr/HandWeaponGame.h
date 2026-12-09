#pragma once

#include "core/Settings.h"
#include "core/Types.h"
#include "game/GameImage.h"
#include "game/Sites.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// The game's side of vr/HandWeapon.h: on the Chasm runtime with [VR]
// HandWeapon the weapon in the figure's hand is drawn where the runtime's gun
// is. Without that runtime - and without [Debug] WeaponLog or WeaponLift,
// which watch and try the same place - nothing of the game is hooked here.

// With one of those: detours the function that works out where an attached
// model's root is (game/Sites.h, AttachedRoot).
void InstallHandWeapon(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings);

// At the game's tick start, on the game's thread, before the game works out
// its models (it does that on other threads too - MEASURED, run
// win-chasm-weapon-hand: all five calls a tick for the weapon in the hand
// came from threads that are not the game's). `figureUnwanted`:
// vr/FigureHide.h. `gunKnown`, `gun`, `unitsPerMetre`: the runtime's gun as
// its origin and axes in the engine's space, where it has one.
// `longGun`: the gun is the long gun - its model's root is taken at its grip
// (chasm/src/gun.rs, rifle; NOT MEASURED, the pistol's fit is the pistol's).
void HandWeaponAtTickStart(bool figureUnwanted, bool gunKnown, const EngineAxes& gun, float unitsPerMetre, bool longGun);

// Once a tick, on the game's thread, before the tick's renders. `pawn`: the
// player's figure, or null. Notes which weapon is in its hand and, with
// WeaponLog, writes what the game holds about it and how often its place was
// worked out since the last call.
void UpdateHandWeapon(void* pawn, UInt32 tick);

// Whether the weapon in the hand is to be drawn in first person, where the
// figure and what it carries are not: with the trial of [Debug] WeaponLift,
// and with [VR] HandWeapon while the runtime's gun has a place to draw it at
// (vr/HandWeapon.h, WeaponAtHand).
bool HandWeaponShown();

// Whether the weapon in the hand is the plugin's to put at the runtime's gun
// at all ([VR] HandWeapon on a runtime with a gun in the hand).
bool HandWeaponAtGun();

}  // namespace blvr::vr
