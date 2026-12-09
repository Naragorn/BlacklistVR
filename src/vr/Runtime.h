#pragma once

#include "core/Types.h"
#include "game/EngineTypes.h"
#include "vr/ChasmLink.h"
#include "vr/EyeProjection.h"
#include "vr/GameAmmo.h"
#include "vr/OpenVRTypes.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// The headset as the runtime describes it, read once at the start.
struct HeadsetInfo {
	UInt32 eyeWidth = 0;    // the size the runtime asks an eye to be drawn at
	UInt32 eyeHeight = 0;
	float displayHz = 0.0f;
	RawProjection projection[2];
	Pose eyeToHead[2];
	char model[64] = "";
};

// Which runtime shows the pictures: OpenVR's (SteamVR), or the Chasms VR
// Framework's (RustVR), which blvr_chasm.dll beside the plugin connects to
// (vr/ChasmLink.h).
enum class RuntimeKind : UInt8 { OpenVR, Chasm };

// "openvr" or "chasm", in any case; anything else is OpenVR, and *known says
// whether the text was one of the two.
inline RuntimeKind RuntimeKindByName(const char* name, bool* known) {
	const auto same = [](const char* a, const char* b) {
		for (; *a != 0 && *b != 0; ++a, ++b) {
			const char x = *a >= 'A' && *a <= 'Z' ? static_cast<char>(*a - 'A' + 'a') : *a;
			if (x != *b) {
				return false;
			}
		}
		return *a == *b;
	};
	*known = name != nullptr && (same(name, "openvr") || same(name, "chasm"));
	return *known && same(name, "chasm") ? RuntimeKind::Chasm : RuntimeKind::OpenVR;
}

// Where an eye's view stood in the game's world when it was drawn: the
// view's base and heading (vr/ViewBase.h; the engine's sense, radians) and
// the recenter reference the head was taken against.
struct ViewMapping {
	bool known = false;
	game::Vector base;
	float baseYaw = 0.0f;
	float referenceYaw = 0.0f;
	Vec3 referencePosition;
};

// What a runtime that draws more than the eyes' pictures is told with them
// (FinishSubmit).
struct FrameReport {
	bool world = false;     // the eyes' pictures are views of the game's world
	bool directed = false;  // a shot the game directs: its camera does not follow the figure
	bool covered = false;   // a menu or a dialog covers the game
	bool rig = false;       // the runtime's own body and hands are wanted
	bool drawsBody = false; // and the game draws the figure for them (RuntimeGameDrawsBody)
	bool crouched = false;  // Sam crouches (RuntimeGameStance)
	float eyeAboveFeet = 0.0f;  // his eyes over his feet, metres; 0: not known
	float unitsPerMetre = 0.0f;
	ViewMapping eye[2];     // what each eye's picture was drawn with
	ViewMapping now;        // the newest
	Pose head;              // the head now, in tracking space
};

// Loads the OpenVR client library and starts a scene application.
// `library`: a file name beside BlacklistVR.asi ([Debug] OpenVRLibrary, the
// harness's stand-in), or empty for openvr_api.dll. False when there is no
// library, no runtime or no headset; the log says which, and the game runs
// flat.
// `runtime` ([VR] Runtime) "Chasm": loads blvr_chasm.dll beside
// BlacklistVR.asi instead and finds the framework's runtime, which has to
// run already; `library` is not used. A name that is neither is OpenVR, and
// the log says so.
bool StartRuntime(const char* runtime, const char* library);
bool RuntimeActive();

// What the player's hands ask for in the runtime's newest frame, and the
// turning it asks for so far (vr/HandInput.h). False with a runtime that
// reads no controllers for the game (OpenVR: the game is played with mouse,
// keys or a gamepad), and while the framework's has not acknowledged the game.
bool RuntimeHands(chasm::LinkHands& hands, float& turnTotal);
// The turning the game has answered for, told to the runtime with its state.
void NoteTurnApplied(float total);
// While a menu covers the game, its part of the frame (the frame's pixels) as
// the runtime's panel shows it (vr/MenuPointer.h). False with OpenVR.
bool RuntimeMenuPart(PixelRect& part);
// Gun `kind` (chasm::kGunPistol, kGunRifle) as the runtime's hands have it
// (vr/HandGun.h). False with OpenVR, and while the framework's runtime has no
// such gun of the game's in its world.
bool RuntimeGun(UInt32 kind, chasm::LinkGun& gun);
// The game's ammunition for that gun, each tick (vr/GameAmmoGame.h): the
// runtime's gun holds what the game's does. Nothing with OpenVR.
void RuntimeGunAmmo(UInt32 kind, const AmmoCounts& counts);
// The guns the game carries a weapon for (vr/Armoury.h). Nothing with OpenVR.
void RuntimeGunsCarried(UInt32 guns);
// How the game's weapon for gun `kind` fires (vr/GameAmmo.h). Nothing with OpenVR.
void RuntimeGunFire(UInt32 kind, const FireTold& fire);
// The player's body as the framework's runtime solved it (vr/ChasmLink.h,
// LinkBody). False with OpenVR and while the runtime has none.
bool RuntimeBody(chasm::LinkBody& body);
// Whether the game draws the figure posed by the runtime's body: the runtime
// is told to draw none of its own (vr/FigureBodyGame.h). Nothing with OpenVR.
void RuntimeGameDrawsBody(bool draws);
// Sam's stance and his eyes over his feet (metres, 0: not known) for the
// runtime's crouch by the player's own (vr/FigureCrouch.h); with the next
// state. Nothing with OpenVR.
void RuntimeGameStance(bool crouched, float eyeAboveFeet);
// How far the runtime holds the view up while its duck crouches Sam
// (metres; TrackingControl's height_comp). 0 with OpenVR.
float RuntimeHeightComp();
// How far the player ducks for real while that crouches Sam (metres under
// upright; the protocol's Intents::crouch). 0 with OpenVR.
float RuntimeDuckDepth();
// The interface in pieces at the gun and the wrist (vr/HudPieces.h); count 0:
// one panel. Nothing with OpenVR.
void RuntimeHudPieces(UInt32 flags, const chasm::LinkHudPiece* pieces, UInt32 count);
RuntimeKind ActiveRuntime();
const HeadsetInfo& Headset();

// Blocks until the compositor wants the next frame and gives the head pose
// to render it with (tracking space). False when the pose is not valid.
bool WaitPoses(openvr::HmdMatrix34& head);

// The head pose as predicted for `secondsFromNow`, without waiting: for what
// the game reckons with before the frame is rendered (its aim). False when
// the pose is not valid.
bool HeadPoseNow(float secondsFromNow, openvr::HmdMatrix34& head);

// Hands one eye's picture (an ID3D11Texture2D) to the compositor: the part
// of it inside `bounds` is the eye's own frustum (vr/EyeProjection.h). With
// `renderedWith` the pose the picture was rendered with goes along
// (Submit_TextureWithPose): the compositor turns an older picture to where
// the head is now. Returns the compositor's error code, 0 for none.
int SubmitEye(int eye, void* texture, const EyeBounds& bounds, const openvr::HmdMatrix34* renderedWith);

// After the eyes of a tick, or of a picture that is no view of the world,
// were handed over with SubmitEye. OpenVR: nothing to do. Chasm: both eyes'
// pictures go into one slot of the runtime's textures and are published
// together, with what the report says of them, and the game's state is
// written.
void FinishSubmit(const FrameReport& report);

// Whether the runtime itself asked for a recenter since this was last asked
// (Chasm: its menu's recenter). OpenVR: never.
bool RuntimeAsksRecenter();

// The screen in the room (vr/FlatScreen.h): an overlay, which the runtime
// draws itself into each eye from the head's pose of the moment. Whether the
// runtime gave one.
bool ScreenReady();

// Shows the screen: `sharedHandle` is the DXGI share handle of its picture,
// `part` the part of the picture it shows, `inRoom` where it stands in
// tracking space, `widthMetres` how wide it is. The runtime's error, 0 for
// none; the log says the first error and when it is over.
int ShowScreen(void* sharedHandle, const EyeBounds& part, const Pose& inRoom, float widthMetres);
void HideScreen();

// The interface's layer in the room (vr/HudLayer.h): a second overlay, at the
// same place, with the picture's own alpha - clear where the interface drew
// nothing. As ShowScreen.
bool LayerReady();
// sideBySide: the picture holds one for each eye, the left eye's in its left
// half; `widthMetres` is then the width the runtime is to be told for it
// (vr/OpenVRTypes.h, kOverlayFlagSideBySideParallel).
int ShowLayer(void* sharedHandle, const EyeBounds& part, const Pose& inRoom, float widthMetres, bool sideBySide);
void HideLayer();
// Whether the layer may be a picture for each eye, side by side. Chasm: no -
// its HUD texture is one picture, which the runtime places itself.
bool LayerTakesPair();

// The plugin's own reticle (vr/ReticleDot.h): a third overlay, fixed to the
// head, `distance` metres ahead of it. Made at its first showing.
void ShowDot(bool show, float distance);

// What the compositor measured about the last frame it has figures for: the
// GPU time of the game's render as it saw it, and how often the frame was
// shown. False when the runtime has none (the stand-in).
bool LastFrameTiming(openvr::CompositorFrameTiming& timing);

// Whether SteamVR has asked the application to quit since the last call.
bool QuitRequested();

}  // namespace blvr::vr
