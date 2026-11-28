#pragma once

#include "core/Types.h"
#include "vr/EyeProjection.h"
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

// Loads the OpenVR client library and starts a scene application.
// `library`: a file name beside BlacklistVR.asi ([Debug] OpenVRLibrary, the
// harness's stand-in), or empty for openvr_api.dll. False when there is no
// library, no runtime or no headset; the log says which, and the game runs
// flat.
bool StartRuntime(const char* library);
bool RuntimeActive();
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
