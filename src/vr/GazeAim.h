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
// How. The game's logic asks one function where the camera looks
// (game/Sites.h, CameraRotation); the camera's own update and the renderer
// do not go through it. While the gaze aims, that function's answer is the
// camera's heading plus the head's direction - the direction the middle of
// the picture shows (vr/Director.cpp renders with the same reckoning). The
// camera's own state is never written, so the camera neither follows the
// head nor circles the player with it.
//
// Pure; tests/GazeAimTest.cpp.

struct GazeState {
	bool wanted = false;         // [VR] HeadAim
	bool reference = false;      // straight ahead is known (the recenter reference)
	bool headPose = false;       // the runtime gives a head pose
	bool playersCamera = false;  // the question is about the player's own camera
	bool cinematic = false;      // the game directs the camera itself
};

inline bool GazeAims(const GazeState& state) {
	return state.wanted && state.reference && state.headPose && state.playersCamera && !state.cinematic;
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
