#pragma once

#include "core/Types.h"
#include "game/GameImage.h"
#include "game/Sites.h"
#include "vr/ChasmLink.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// What the player's hands ask for, given to the game as a gamepad's input
// (vr/HandInput.h has the decisions). Only a runtime that reads controllers
// gives any ([VR] Runtime=Chasm, vr/Runtime.h RuntimeHands); with OpenVR, and
// without a runtime, nothing here touches the game.

// With the game's weapons it reads (vr/GameAmmoGame.h).
void InstallHandInput(const game::GameImage& image, const game::SiteTable& sites);

// At the tick's start, on the game's thread, for the player's viewport: the
// keys that changed go to the game as key events (vr/GazeHooks.h, GiveKey),
// the left stick as its two axes (game/Sites.h, JoyAxis).
// `headRight`: how far the head looks to the right of the game's camera,
// radians. `figure`: the player's figure or null, for the log. Returns the
// turn the camera owes the runtime in this tick, the engine's units to the
// right (0: none).
SInt32 HandInputAtTickStart(void* viewport, float headRight, void* figure);

// The line of the gun in the player's hand, as a pose in the plugin's
// tracking space (vr/HandGun.h, GunAimPose). False while the hand holds none.
bool GunAimNow(Pose& pose);
// The runtime's gun of the game's weapon in the hand (vr/Armoury.h): where
// the game's weapon is drawn. False while the runtime has none of its kind.
bool GameWeaponGun(chasm::LinkGun& gun);
// Whether a key event of the game's own is kept from it: its release of a pad
// key the hands hold (vr/HandInput.h, KeepsDown).
bool HandsKeepDown(int key, int action);
// Whether the gun's line is being kept through a shot in this tick.
bool GunShotNow();

}  // namespace blvr::vr
