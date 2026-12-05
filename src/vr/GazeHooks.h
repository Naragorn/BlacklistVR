#pragma once

#include "core/Settings.h"
#include "game/EngineTypes.h"
#include "game/Sites.h"
#include "render/LayerStereo.h"
#include "vr/ViewBase.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// The hooks of head-gaze aiming (vr/GazeAim.h) and of the plugin's own key,
// on the game's side of things:
//   - the tick's start: whether the gaze aims this tick, and with which head;
//   - the camera's tick: the camera actor's rotation, which the game aims
//     by, given the gaze;
//   - the game's question where its camera looks: answered with the gaze;
//   - the game's reckoning of which way the player walks: kept the camera's;
//   - the camera's look step: the up-and-down part of the player's look
//     input taken out while the gaze aims;
//   - the viewport's input: the recenter key noted.
// Without a VR runtime none of them changes anything.

// What the hooks ask of the director.
struct GazeHost {
	// Called first at the start of the player's tick, on the game's thread.
	void (*tickStarts)() = nullptr;
	// The player's viewport, or null.
	void* (*mainViewport)() = nullptr;
	// The recenter reference - its heading (radians) and place - and whether
	// there is one.
	bool (*reference)(float& yaw, Vec3& position) = nullptr;
	// The actor the player's view is rendered for (the player's figure), or
	// null; for the log only.
	void* (*viewActor)() = nullptr;
	// Whether a menu covers the game and is shown on the screen in the room
	// (vr/FlatScreen.h): the game's own view is then what the screen shows.
	bool (*onScreen)() = nullptr;
	// Whether the interface's stage stands in the room (vr/HudLayer.h): its
	// marks and its reticle are then told as places on that standing stage.
	bool (*stageStands)() = nullptr;
	// How much of that layer's picture the stage takes, across and down
	// (vr/HudLayer.h, StageShare).
	void (*stageShare)(float& across, float& down) = nullptr;
};

void InstallGazeHooks(const game::SiteTable& sites, const Settings& settings, const GazeHost& host);

// While the gaze aims, the camera actor's rotation - which the renderer is
// handed as the picture's direction - holds the gaze. True when `handedIn`
// is that gaze, with the camera's own heading (engine units), which the
// picture is built on instead; false - and yaw untouched - when what was
// handed in is the camera's own word.
bool CameraOwnHeading(const game::Rotator& handedIn, SInt32& yaw);

// Where the eyes' views stand for a camera at `cameraLocation` with the
// heading `cameraYaw` (its own, the engine's units): that place, or nearer to
// the player's figure ([VR] CameraDistance, CameraHeight), or at the figure's
// head ([VR] FirstPerson; vr/ViewBase.h).
game::Vector ViewBaseFor(const game::Vector& cameraLocation, SInt32 cameraYaw);

// A pose in tracking space - one of the runtime's body's joints, say - in
// the engine's space, where the eyes' views stand as the tick starts: as the
// runtime's gun is put there for the game's weapon. False while the gaze does
// not aim (no recenter reference, no camera of the player's).
bool TrackingInEngineNow(const Pose& tracking, EngineAxes& axes);

// Whether the game's camera follows the player's figure in this tick - not
// a shot the game directs (vr/ViewBase.h, FollowsFigure).
bool CameraFollowsFigure();

// What the game's camera is doing in this tick, read as it started.
CameraDoing CameraDoingNow();

// The settings changed while the game runs (core/SettingsApi.h): the hooks
// go by these from now on.
void UpdateGazeSettings(const Settings& settings);

// A key event given to the game as its own input gives one, past the
// plugin's own listening: for what the player's hands ask for
// (vr/HandInputGame.h). False while the viewport's input is not reached.
bool GiveKey(void* viewport, UInt32 key, bool down);

// Whether the recenter key was pressed since this was last asked. The key is
// taken from the key events the game itself gets (core/KeyNames.h, KeyLatch).
bool TakeRecenter();

// The same for the key of [Debug] EyeDumpOnKey.
bool TakeDumpKey();

// The marks the interface was told places for in this tick on its standing
// stage, each with what separates either eye's line to its point from the
// head's middle's (render/LayerStereo.h). Returns how many.
UInt32 LayerMarksOfTick(render::LayerMark* out, UInt32 capacity);

// Whether, in this tick, the interface asked for the reticle's place while
// the head looked past the edge of its standing stage: the game's reticle is
// then not drawn, and the plugin's own is due (vr/ReticleDot.h).
bool ReticleOffStage();

}  // namespace blvr::vr
