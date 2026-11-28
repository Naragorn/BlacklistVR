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
// and the head looks about freely from the camera's place. Looking up and
// down is the head's alone: the up-and-down part of the player's look input
// is taken out where the camera takes it, mouse or stick.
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
// While the gaze aims, all of them say the camera's heading plus the head's
// direction: the direction the middle of the picture shows. The camera's
// state itself - where it stands, where it looks - is never written. What
// the tick fills is given the gaze only after the tick, and the aim rotation,
// which the tick reads, gets the camera's own back before the next one: so
// the camera neither follows the head nor circles the player with it.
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
};

// Why the gaze does not aim, for the log: the first thing missing, in the
// order a player would look for it.
enum class GazeRefusal { None, Off, NoCamera, Cinematic, NoReference, NoHeadPose };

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
// the gaze aims, for the player's own camera. Looking up and down is then
// the head's alone - the camera keeps its pitch, whichever device asks.
inline bool HeadOwnsPitch(bool gazeAims, const void* camera, const void* playersCamera) {
	return gazeAims && camera != nullptr && camera == playersCamera;
}

inline LookInput WithoutPitch(LookInput look) {
	look.upDown = 0.0f;
	return look;
}

}  // namespace blvr::vr
