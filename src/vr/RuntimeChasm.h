#pragma once

#include "vr/Runtime.h"

namespace blvr::vr::chasm {

// The Chasms VR Framework's runtime (RustVR) in the place of OpenVR's, behind
// vr/Runtime.h's functions: blvr_chasm.dll beside the plugin connects to it
// (vr/ChasmLink.h), vr/ChasmSpace.h has the arithmetic.
//
// The runtime is a program of its own (rustvr-play.exe) that owns the headset
// through OpenXR and draws the player's body and hands over the game's
// pictures. It has to run before the game starts.

// Loads the library, finds the runtime and waits for a frame that describes
// the headset. False - and the log says why - when there is no library, no
// runtime, or no tracked headset within the wait.
bool Start(HeadsetInfo& headset);

// The runtime's next frame's head pose; false when it gives none.
bool WaitHead(openvr::HmdMatrix34& head);

// The newest head pose, without waiting.
bool HeadNow(openvr::HmdMatrix34& head);

// One eye's picture for the slot that Finish publishes. Without a pose: the
// head's that WaitHead last gave.
void NoteEye(int eye, void* texture, const EyeBounds& bounds, const openvr::HmdMatrix34* renderedWith);

// The game's interface for the runtime's HUD texture, kept until it is
// dropped or another is noted: `texture` an ID3D11Texture2D of the game's
// device, `part` the part of it that is the interface. screen: what covers
// the game or stands in the world's place (a menu, a film, a loading
// screen) - the runtime shows it as a panel of its own with a laser, and the
// eyes' pictures are not handed over meanwhile. Else: the interface's layer
// over the world. False for no texture.
bool NoteInterface(void* texture, const EyeBounds& part, bool screen);
// Drops the screen (true) or the layer (false), if that is what is kept.
void DropInterface(bool screen);

// Writes the game's state; and where both eyes have a picture, copies them
// into the runtime's textures and publishes them.
void Finish(const FrameReport& report, const HeadsetInfo& headset);

// Whether the runtime's recenter count changed since this was last asked.
bool TakeRecenter();

// The game's ammunition for the runtime's gun `kind` (blvr_chasm_gun_ammo):
// told each tick, before the gun is asked for, so that it arrives holding the
// game's rounds.
void GunAmmo(UInt32 kind, const AmmoCounts& counts);
// The guns the game carries a weapon for (vr/Armoury.h, GunsCarried): those
// the runtime's hands get while its own body is wanted.
void NoteGunsCarried(UInt32 guns);
// How the game's weapon for gun `kind` fires (blvr_chasm_gun_fire); nothing
// where it is not known.
void GunFire(UInt32 kind, const FireTold& fire);
// The player's body as the runtime solved it last (blvr_chasm_body); false
// while there is none.
bool Body(LinkBody& out);
// The interface in pieces (blvr_chasm_hud); count 0: one panel.
void HudPieces(UInt32 flags, const LinkHudPiece* pieces, UInt32 count);
// Whether the game draws the figure for the runtime's body (kStateDrawsBody
// with the next state).
void NoteGameDrawsBody(bool draws);
// Sam's stance and his eyes over his feet, with the next state.
void NoteGameStance(bool crouched, float eyeAboveFeet);
// The newest frame's height compensation (metres).
float HeightComp();
// How far the player ducks for real while that crouches the game (metres
// under upright; the newest frame's hands), else 0.
float DuckDepth();

// What the player's hands ask for in the newest frame taken, and the turning
// the runtime asks for so far. False before the runtime acknowledged the game.
bool Hands(LinkHands& hands, float& turnTotal);
// The menu's part of the frame while a menu covers the game (the HUD texture
// is a copy of it), in the frame's pixels. False with no menu handed over.
bool MenuPart(PixelRect& part);
// The turning answered for: goes out with the game's state.
void NoteTurnApplied(float total);
// Gun `kind` as the runtime has it now (its `kind` written). False while it
// has no such gun of the game's - not asked for, or not arrived yet.
bool Gun(UInt32 kind, LinkGun& gun);

}  // namespace blvr::vr::chasm
