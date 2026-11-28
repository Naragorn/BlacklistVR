#pragma once

#include <cmath>

#include "core/Types.h"
#include "game/EngineTypes.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// Head-gaze aiming: the aim - the crosshair, the shot, what the game takes
// for "where the player looks" - is where the head looks. The camera itself
// is not the head's: mouse and stick turn it round the player as in the flat
// game, the player's figure stays where they put it and walks by the camera,
// and the head looks about freely from the camera's place. The picture's
// horizon is the room's, whatever the camera's pitch (vr/Director.cpp builds
// an eye on the camera's place and heading alone): looking up and down with
// mouse or stick therefore does not tilt the view - it carries the camera up
// and down round the player, as the game's camera goes when it looks down or
// up at them ([VR] CameraUpDown). With that setting off, the up-and-down part
// of the look input is taken out where the camera takes it, and the camera
// stays level.
//
// How. The game's logic learns where the camera looks in several places,
// all filled from the camera's own state:
//   - the camera's AIM rotation, worked out by the camera's tick
//     (game/EngineLayout.h, kCameraAimRotation): a shot goes by it, and the
//     player's figure turns to it when it fires;
//   - the rotations of the camera's actor and of the player's controller,
//     which the same tick fills (game/Sites.h, CameraTick);
//   - a function it asks (CameraRotation): the controller's view rotation
//     comes from there. Seen with this part alone: the prompt for a thing to
//     use comes up when the head looks at the thing (run win-shot of 23:05).
//   - the camera's aim TRACE, once a tick, along the aim rotation the tick
//     has just worked out (game/Sites.h, AimTrace): what stands under the
//     reticle - a shot strikes there when the trace hit something.
// While the gaze aims, all of them say the camera's heading plus the head's
// direction: the direction the middle of the picture shows. The camera's
// state itself - where it stands, where it looks - is never written. What
// the tick fills is given the gaze only after the tick, and the aim rotation,
// which the tick reads, gets the camera's own back before the next one: so
// the camera neither follows the head nor circles the player with it. The
// trace inside the tick gets the gaze for its own length only.
//
// The renderer takes the picture's direction from the actor too; the picture
// is therefore built on the camera's own heading, kept aside, not on what
// the actor says (vr/GazeHooks.h, CameraOwnHeading).
//
// Pure; tests/GazeAimTest.cpp.

struct GazeState {
	bool wanted = false;         // [VR] HeadAim
	bool reference = false;      // straight ahead is known (the recenter reference)
	bool headPose = false;       // the runtime gives a head pose
	bool playersCamera = false;  // the question is about the player's own camera
	bool cinematic = false;      // the game directs the camera itself
	bool onScreen = false;       // a menu covers the game and is shown on the screen in the room
};

// Why the gaze does not aim, for the log: the first thing missing, in the
// order a player would look for it.
enum class GazeRefusal { None, Off, NoCamera, Cinematic, OnScreen, NoReference, NoHeadPose };

inline GazeRefusal WhyNot(const GazeState& state) {
	if (!state.wanted) {
		return GazeRefusal::Off;
	}
	if (!state.playersCamera) {
		return GazeRefusal::NoCamera;
	}
	if (state.cinematic) {
		return GazeRefusal::Cinematic;
	}
	if (state.onScreen) {
		// The screen shows the game's own view: the camera's word stays the
		// camera's, or the picture on the screen would turn with the head.
		return GazeRefusal::OnScreen;
	}
	if (!state.reference) {
		return GazeRefusal::NoReference;
	}
	return state.headPose ? GazeRefusal::None : GazeRefusal::NoHeadPose;
}

inline const char* RefusalText(GazeRefusal refusal) {
	switch (refusal) {
	case GazeRefusal::None: return "the gaze aims";
	case GazeRefusal::Off: return "the gaze does not aim: head-gaze aiming is off";
	case GazeRefusal::NoCamera: return "the gaze does not aim: the player has no camera of their own here";
	case GazeRefusal::Cinematic: return "the gaze does not aim: the game directs the camera";
	case GazeRefusal::OnScreen: return "the gaze does not aim: a menu is shown on the screen in the room";
	case GazeRefusal::NoReference: return "the gaze does not aim: no reference yet (no head pose so far)";
	case GazeRefusal::NoHeadPose: return "the gaze does not aim: the runtime gives no head pose";
	}
	return "the gaze does not aim";
}

inline bool GazeAims(const GazeState& state) { return WhyNot(state) == GazeRefusal::None; }

// The renderer is handed the camera actor's rotation as the picture's
// direction, and while the gaze aims that rotation is the gaze. Whether the
// picture is to stand on the camera's own heading, kept aside, instead: only
// when what was handed in is exactly the gaze that was last put into the
// actor - not another camera's rotation, not a new level's.
inline bool PictureStandsOnOwnHeading(bool gazeWasPut, const game::Rotator& handedIn, const game::Rotator& gazePut) {
	return gazeWasPut && handedIn.pitch == gazePut.pitch && handedIn.yaw == gazePut.yaw && handedIn.roll == gazePut.roll;
}

// Whether one question about a camera's direction is answered with the gaze.
// Not the question the game asks to know which way the player walks
// (game/Sites.h, MoveDirection - walkQuestions counts how deep inside it the
// caller is): the keys and the stick move the player by the camera, as in
// the flat game, wherever the head looks. Not another camera's, not another
// thread's.
inline bool GazeAnswers(bool gazeAims, UInt32 walkQuestions, const void* askedCamera, const void* playersCamera,
                        UInt32 askingThread, UInt32 gameThread) {
	return gazeAims && walkQuestions == 0 && askedCamera != nullptr && askedCamera == playersCamera &&
	       askingThread == gameThread;
}

// Whether the camera's aim trace of a tick runs along the gaze: the player's
// own camera, the game's thread, while the gaze aims.
inline bool TraceGetsGaze(bool gazeAims, const void* camera, const void* playersCamera, UInt32 thread, UInt32 gameThread) {
	return gazeAims && camera != nullptr && camera == playersCamera && thread == gameThread;
}

// Whether the aim rotation found in the camera is the gaze already - exactly
// what was last put there - and not the camera's own, which the tick works
// out anew before the trace. The gaze is not added to a gaze.
inline bool AimHoldsGaze(bool gazeWasPut, const game::Rotator& aim, const game::Rotator& put) {
	return gazeWasPut && aim.pitch == put.pitch && aim.yaw == put.yaw && aim.roll == put.roll;
}

// Where a point lies as seen from another, as the engine's rotation (heading
// and pitch, no roll) - for the log: where the aim's trace struck, to set
// beside where the gaze looks. The same point: no direction.
inline game::Rotator DirectionTo(const game::Vector& from, const game::Vector& to) {
	const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
	const float flat = std::sqrt(x * x + y * y);
	if (flat < 1e-6f && std::fabs(z) < 1e-6f) {
		return {0, 0, 0};
	}
	const SInt32 yaw = flat < 1e-6f ? 0 : RadiansToRotatorUnits(std::atan2(y, x));
	return {RadiansToRotatorUnits(std::atan2(z, flat)), yaw, 0};
}

// The reticle. The game draws it where its own aim meets the picture: a
// place the camera keeps, as a fraction of the viewport and in its pixels
// (game/EngineLayout.h, kCameraReticleFraction), a little above the middle.
// While the gaze aims the shot goes where the head looks - the middle of the
// eye's picture, where the middle of the interface's plane is - so the place
// the interface is told becomes the viewport's middle. Only the place the
// camera itself keeps is moved (place == pixels), and only when its fraction
// says how large the viewport is. True when it was moved.
//
// With the interface's stage standing in the room (vr/HudLayer.h) the head
// looks at any point of it, or past it: the place becomes the fractions u, v
// of the viewport - where the head's line of sight meets the stage. A place
// off the stage (a fraction below 0 or above 1) is told as it is: the reticle
// then lies outside what the interface draws.
inline bool ReticleTo(game::Vector& place, const game::Vector& fraction, const game::Vector& pixels, float u, float v) {
	if (place.x != pixels.x || place.y != pixels.y || !(fraction.x > 1e-3f) || !(fraction.y > 1e-3f)) {
		return false;
	}
	place.x = pixels.x / fraction.x * u;
	place.y = pixels.y / fraction.y * v;
	return true;
}

inline bool ReticleToMiddle(game::Vector& place, const game::Vector& fraction, const game::Vector& pixels) {
	return ReticleTo(place, fraction, pixels, 0.5f, 0.5f);
}

// Where the gaze looks, as the engine's rotation: the camera's heading plus
// the head's turn, the head's pitch alone (the picture's horizon is the
// room's, whatever the camera's pitch), the camera's roll. head: the head
// against the recenter reference.
inline game::Rotator GazeRotation(const game::Rotator& camera, const Pose& head) {
	const game::Rotator turned = ToEngineCamera(head, {0.0f, 0.0f, 0.0f}, 0.0f, 1.0f).rotation;
	return {turned.pitch, camera.yaw + turned.yaw, camera.roll};
}

// The player's look input of a tick as the camera is about to take it
// (game/EngineLayout.h, kCameraLookInput): the mouse's and the stick's,
// whatever they are bound to, after the game has shaped them.
struct LookInput {
	float sideways = 0.0f;
	float upDown = 0.0f;
};

// Whether the up-and-down part is taken out before the camera gets it: while
// the gaze aims, for the player's own camera, when the camera is not to rise
// and sink with it (cameraUpDown: [VR] CameraUpDown). The camera then keeps
// its pitch, and with it its height, whichever device asks.
inline bool HeadOwnsPitch(bool gazeAims, bool cameraUpDown, const void* camera, const void* playersCamera) {
	return gazeAims && !cameraUpDown && camera != nullptr && camera == playersCamera;
}

inline LookInput WithoutPitch(LookInput look) {
	look.upDown = 0.0f;
	return look;
}

}  // namespace blvr::vr
