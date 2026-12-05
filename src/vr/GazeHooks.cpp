#include "vr/GazeHooks.h"

#include <cmath>
#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/KeyNames.h"
#include "core/Log.h"
#include "core/Readable.h"
#include "core/SettingsApi.h"
#include "game/EngineLayout.h"
#include "game/TickTap.h"
#include "vr/CameraBlend.h"
#include "vr/FigureBonesGame.h"
#include "vr/FigureHide.h"
#include "vr/GazeAim.h"
#include "vr/HandGun.h"
#include "vr/HandInputGame.h"
#include "vr/HandWeapon.h"
#include "vr/HandWeaponGame.h"
#include "vr/HudPlacement.h"
#include "vr/Runtime.h"
#include "vr/TrialKeysGame.h"
#include "vr/TurnHold.h"
#include "vr/ViewBase.h"
#include "vr/ViewNotes.h"

namespace blvr::vr {
namespace {

using game::Field;
using game::Rotator;
using game::Vector;

using GetActorCameraFn = void*(__thiscall*)(void*);
// thiscall, the viewport in ecx; the replacement is fastcall with edx unused.
using CauseInputEventFn = int(__thiscall*)(void*, void*, int, int, float, int, int);
// thiscall, the camera's actor in ecx, ret 4; the replacement is fastcall
// with edx unused.
using CameraRotationFn = Rotator*(__thiscall*)(void*, Rotator*);
using MoveDirectionFn = void(__thiscall*)(void*);
using CameraLookFn = void(__thiscall*)(void*);
using CameraTickFn = void(__thiscall*)(void*);
using AimTraceFn = void(__thiscall*)(void*);
// thiscall on the camera's actor, ret 4.
using ReticlePlaceFn = Vector*(__thiscall*)(void*, Vector*);
// thiscall on the viewport, ret 10h.
using JoyAxisFn = void(__thiscall*)(void*, void*, int, float, float);

GetActorCameraFn g_getActorCamera = nullptr;
CauseInputEventFn g_causeInputEvent = nullptr;
CameraRotationFn g_cameraRotation = nullptr;
MoveDirectionFn g_moveDirection = nullptr;
CameraLookFn g_cameraLook = nullptr;
CameraTickFn g_cameraTick = nullptr;
AimTraceFn g_aimTrace = nullptr;
ReticlePlaceFn g_reticlePlace = nullptr;
// thiscall on the camera's actor, ret 8.
using WorldToViewportFn = Vector*(__thiscall*)(void*, Vector*, const Vector*);
WorldToViewportFn g_worldToViewport = nullptr;
// The last point the interface asked about, for the log: where it is, where
// the game's camera sees it in the viewport, and where it was put.
struct MarkSeen {
	bool any = false;
	Vector world{}, games{}, heads{};
};
MarkSeen g_mark;
JoyAxisFn g_joyAxis = nullptr;
// Whether the gaze was put into the camera actor's rotation (CameraTickHook),
// what was put there, and the camera's own heading it stands on. Kept until
// the camera's next tick: a paused game renders on without one.
bool g_gazeInActor = false;
Rotator g_gazePut{};
SInt32 g_ownHeading = 0;
// The camera's aim rotation (game/EngineLayout.h, kCameraAimRotation) holds
// the gaze between the camera's ticks and gets the camera's own back before
// the next one: in which camera object, and what it held.
void* g_aimHeldIn = nullptr;
Rotator g_ownAim{};
Rotator g_aimPut{};  // the gaze as it was put there

Settings g_settings;
GazeHost g_host;
bool g_reticleOff = false;  // ReticleOffStage
// The marks told a place on the standing stage in this tick (LayerMarksOfTick).
render::LayerMark g_marks[render::kLayerMarks];
UInt32 g_markCount = 0;
DWORD g_startTick = 0;
UInt32 g_recenterKey = 0;
UInt32 g_keysLogged = 0;
KeyLatch g_recenter;
KeyChord g_recenterPad;  // [VR] RecenterPad
UInt32 g_firstPersonKey = 0;  // [VR] FirstPersonKey
KeyLatch g_firstPersonPressed;
UInt32 g_dumpKey = 0;  // [Debug] EyeDumpOnKey
KeyLatch g_dump;
KeyHold g_hold;         // [Debug] HoldKey
KeyTaps g_taps;         // [Debug] TapKeys
bool g_sendingHold = false;
// With [Debug] AimLog: the axis events the game got since the last log line,
// by key - which axes a mouse or a pad sends, and how much.
struct AxisSeen {
	UInt32 count = 0;
	float sum = 0.0f;
};
AxisSeen g_axes[256];

// Head-gaze aiming as decided at the tick's start (GazeAtTickStart). All of
// it is the game's thread's.
struct GazeTick {
	bool aims = false;           // the game is told its camera looks where the head looks
	Pose head;                   // the head, against the recenter reference
	Pose aim;                    // what the game is told: the head, or the line of the gun in the hand
	bool byGun = false;          // it is the gun's line
	bool gunKnown = false;       // the runtime's gun has a pose of its own (vr/HandWeapon.h, GunPose)
	bool gunLong = false;        // and that gun is the long gun
	Pose gun;                    // that pose, against the recenter reference
	float referenceYaw = 0.0f;   // the recenter reference the head and the gun are taken against
	Vec3 referencePosition;
	void* actor = nullptr;       // the player's camera actor
	void* camera = nullptr;      // its camera object
	void* controller = nullptr;  // and the player's controller
	void* viewport = nullptr;    // the player's viewport
	DWORD thread = 0;            // the game's thread
	UInt32 walkQuestions = 0;    // how deep the game's thread is inside MoveDirection
};
GazeTick g;

// The turn the runtime's stick asks of the player's camera in this tick
// (vr/HandInput.h, TurnLedger): added to the camera's working heading where
// its look step begins (CameraLookHook). A turn asked while the camera takes
// no look step is dropped with the tick; one asked while the camera blends
// waits for the blend's end (vr/TurnHold.h, TurnNow).
void* g_playersCamera = nullptr;
SInt32 g_turnOwed = 0;
TurnHold g_turnHold;

// What the game's camera is doing in this tick (game/EngineLayout.h,
// kCameraState), read at the tick's start; whether that is following the
// figure, and how much of the nearer view is in effect (vr/ViewBase.h).
CameraDoing g_doing;
float g_kindSeconds = 0.0f;  // how long the camera has been of this kind
bool g_follows = false;
float g_closerShare = 0.0f;

using mem::Readable;

HudPlane StagePlaneOf(const Settings& settings) {
	HudPlane plane;
	plane.distance = settings.hudDistance;
	plane.widthDegrees = settings.hudWidth;
	plane.lowerDegrees = settings.hudLower;
	return plane;
}

// A mark told a place on the standing stage: kept for the tick with where
// each eye sees its point, unless one was told (nearly) the same place - the
// interface asks about a point more than once.
void NoteMark(const StagePoint& told, float right, float up, float ahead) {
	if (g_markCount >= render::kLayerMarks) {
		return;
	}
	for (UInt32 i = 0; i < g_markCount; ++i) {
		if (std::fabs(g_marks[i].u - told.u) < 0.004f && std::fabs(g_marks[i].v - told.v) < 0.004f) {
			return;
		}
	}
	render::LayerMark mark;
	mark.u = told.u;
	mark.v = told.v;
	for (int eye = 0; eye < 2; ++eye) {
		if (!EyeShiftOnStage(StagePlaneOf(g_settings), g.head, Headset().eyeToHead[eye].position, right, up, ahead, mark.du[eye],
		                     mark.dv[eye])) {
			return;
		}
	}
	g_marks[g_markCount++] = mark;
}

// Seconds since this was last asked; none the first time.
float SecondsSinceLastTick() {
	static LARGE_INTEGER s_last = {};
	LARGE_INTEGER now = {}, frequency = {};
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&frequency);
	const bool known = s_last.QuadPart != 0 && frequency.QuadPart > 0;
	const float seconds =
	    known ? static_cast<float>(static_cast<double>(now.QuadPart - s_last.QuadPart) / static_cast<double>(frequency.QuadPart)) : 0.0f;
	s_last = now;
	return seconds;
}

// What a camera object says it is doing; nothing known without one.
CameraDoing DoingOf(void* camera) {
	CameraDoing doing;
	if (camera == nullptr) {
		return doing;
	}
	void* state = Field<void*>(camera, game::kCameraState);
	if (state == nullptr || !Readable(state, game::kCameraStateMode + sizeof(SInt32))) {
		return doing;
	}
	doing.known = true;
	doing.kind = Field<SInt32>(state, game::kCameraStateKind);
	doing.mode = Field<SInt32>(state, game::kCameraStateMode);
	return doing;
}

// What the camera is doing in this tick, whether it follows the figure and
// how much of the nearer view is in effect with that (vr/ViewBase.h).
void NoteCamera(void* camera) {
	const CameraDoing doing = DoingOf(camera);
	const float seconds = SecondsSinceLastTick();
	const bool sameKind = doing.known == g_doing.known && doing.kind == g_doing.kind;
	const bool same = sameKind && doing.mode == g_doing.mode;
	g_kindSeconds = sameKind ? g_kindSeconds + seconds : 0.0f;
	g_doing = doing;
	const bool followed = g_follows;
	g_follows = FollowsFigure(doing, followed, g_kindSeconds);
	g_closerShare = CloserShare(g_closerShare, g_follows, seconds);
	if (g_settings.aimLog && (!same || followed != g_follows)) {
		BLVR_LOG("Camera: kind %d, mode %d%s - %s", doing.kind, doing.mode, doing.known ? "" : " (no state to read)",
		         g_follows ? "it follows the figure" : "it does not follow the figure");
	}
}

// The camera object of a player controller: the controller's camera actor
// (GetActorCamera) holds it, and it names that actor as its owner
// (game/EngineLayout.h). Anything else - no actor, memory that cannot be
// read, an object that does not point back - is no camera.
// `why` gets a word for the log on what was missing.
void* CameraObjectOf(void* controller, const char*& why) {
	void* actor = g_getActorCamera != nullptr ? g_getActorCamera(controller) : nullptr;
	if (actor == nullptr) {
		why = "the controller has no camera actor";
		return nullptr;
	}
	if (!Readable(actor, game::kCameraActorObject + 4)) {
		why = "the camera actor's memory cannot be read";
		return nullptr;
	}
	void* camera = Field<void*>(actor, game::kCameraActorObject);
	if (camera == nullptr) {
		why = "the camera actor holds no camera object";
		return nullptr;
	}
	if (!Readable(camera, game::kCameraObjectSize)) {
		why = "the camera object's memory cannot be read";
		return nullptr;
	}
	if (Field<void*>(camera, game::kCameraOwner) != actor) {
		why = "the camera object does not name the actor as its owner";
		return nullptr;
	}
	why = "";
	return camera;
}

// The player's keys and look input on their way into the game
// (UWindowsViewport's CauseInputEvent, the viewport's virtual +78h). The
// plugin's own key is noted; everything passes as it is.
int __fastcall CauseInputEventHook(void* viewport, void*, void* input, int key, int action, float delta, int controller,
                                   int unknown) {
	if (!g_sendingHold && g_hold.Swallows(key, action, game::kInputActionRelease)) {
		return 0;
	}
	// A pad key the player's hands hold stays down: the game's input update
	// lets go of it by itself (vr/HandInput.h, KeepsDown). The hands' own
	// release does not come through here (GiveKey).
	if (HandsKeepDown(key, action)) {
		static UInt32 s_said = 0;
		if (s_said < 12) {
			++s_said;
			BLVR_LOG("Hands: the game lets go of key %02Xh by itself while the hands hold it - kept down", key);
		}
		return 0;
	}
	g_recenter.OnEvent(g_recenterKey, key, action, game::kInputActionPress);
	g_firstPersonPressed.OnEvent(g_firstPersonKey, key, action, game::kInputActionPress);
	// The gamepad's recenter: two buttons together. The press that completes
	// the pair, and its release, are kept from the game.
	if (g_recenterPad.OnEvent(key, action, game::kInputActionPress, game::kInputActionRelease)) {
		if (g_keysLogged < g_settings.keyLog) {
			++g_keysLogged;
			BLVR_LOG("Key: kept from the game - key %02Xh, action %d (the gamepad's recenter)", key, action);
		}
		return 0;
	}
	g_dump.OnEvent(g_dumpKey, key, action, game::kInputActionPress);
	NoteTrialKey(key, action);
	if (action != game::kInputActionAxis && g_keysLogged < g_settings.keyLog) {
		++g_keysLogged;
		DWORD process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		BLVR_LOG("Key: the game takes key %02Xh, action %d, delta %.2f, controller %d (the keyboard's own state of it: %s; "
		         "the window in front is %s)",
		         key, action, delta, controller, (GetAsyncKeyState(key & 0xFF) & 0x8000) != 0 ? "down" : "up",
		         process == GetCurrentProcessId() ? "the game's" : "another program's");
	}
	if (g_settings.aimLog && action == game::kInputActionAxis) {
		AxisSeen& seen = g_axes[key & 0xFF];
		++seen.count;
		seen.sum += delta;
	}
	return g_causeInputEvent(viewport, input, key, action, delta, controller, unknown);
}

// A gamepad's stick or trigger on its way into the game (game/Sites.h,
// JoyAxis) - these do not come through CauseInputEvent. Hooked with [Debug]
// AimLog only, and only counted: which axes a pad sends, and how much.
void __fastcall JoyAxisHook(void* viewport, void*, void* input, int key, float value, float seconds) {
	if (value != 0.0f) {
		AxisSeen& seen = g_axes[key & 0xFF];
		++seen.count;
		seen.sum += value;
	}
	g_joyAxis(viewport, input, key, value, seconds);
}

// Where the player's camera looks, as the game's logic asks it (game/Sites.h,
// CameraRotation). While the gaze aims the answer is where the head looks:
// the camera's heading plus the head's direction (vr/GazeAim.h). The
// camera's own state is not touched.
Rotator* __fastcall CameraRotationHook(void* actor, void*, Rotator* out) {
	Rotator* answer = g_cameraRotation(actor, out);
	if (out != nullptr && GazeAnswers(g.aims, g.walkQuestions, actor, g.actor, GetCurrentThreadId(), g.thread)) {
		*out = GazeRotation(*out, g.aim);
	}
	return answer;
}

// The camera's tick (game/Sites.h, CameraTick). It works out, from the
// camera's own rotation, what the game's logic then goes by:
//   - the camera's aim rotation, in the camera object - a shot goes by it,
//     and the player's figure turns to it when it fires;
//   - the rotation of the camera's actor and of the player's controller -
//     the game's logic asks those too, and the renderer is handed the actor's.
// While the gaze aims, all three are given the gaze once the tick is over.
// The tick reads its own aim rotation, so that one gets the camera's own back
// before the next tick; the other two the tick rewrites before it reads them.
// Nothing of the gaze comes back into the camera: it stays where the mouse
// and the stick put it.
void __fastcall CameraTickHook(void* actor, void*) {
	const bool players = actor != nullptr && actor == g.actor && GetCurrentThreadId() == g.thread;
	void* camera = players ? Field<void*>(actor, game::kCameraActorObject) : nullptr;
	if (camera != nullptr && camera == g_aimHeldIn) {
		Field<Rotator>(camera, game::kCameraAimRotation) = g_ownAim;
	}
	if (players) {
		g_aimHeldIn = nullptr;
	}
	g_cameraTick(actor);
	if (!players) {
		return;
	}
	const bool gaze = camera != nullptr && camera == g.camera &&
	                  GazeAnswers(g.aims, 0, actor, g.actor, GetCurrentThreadId(), g.thread);
	g_gazeInActor = gaze && !g_settings.gazeSkipsActor;
	if (!gaze) {
		return;
	}
	const Rotator own = Field<Rotator>(camera, game::kCameraWorkingRotation);
	g_ownHeading = own.yaw;
	g_gazePut = GazeRotation(own, g.aim);
	if (!g_settings.gazeSkipsAim) {
		g_ownAim = Field<Rotator>(camera, game::kCameraAimRotation);
		g_aimPut = GazeRotation(g_ownAim, g.aim);
		Field<Rotator>(camera, game::kCameraAimRotation) = g_aimPut;
		g_aimHeldIn = camera;
	}
	if (g_gazeInActor) {
		Field<Rotator>(actor, game::kActorRotation) = g_gazePut;
		if (g.controller != nullptr) {
			Field<Rotator>(g.controller, game::kActorRotation) = g_gazePut;
		}
	}
}

// What the aim's trace did at a shot from the gun in the hand, in the log:
// where it started and how far what it struck lies from the gun's line and
// from the same line drawn from the view's place (the first dozen shots).
void SayGunTrace(const Vector& base, SInt32 heading, const Vector& start) {
	static bool s_shot = false;
	static UInt32 s_said = 0;
	const bool shot = GunShotNow();
	if (shot == s_shot) {
		return;
	}
	s_shot = shot;
	if (!shot || s_said >= 12 || !Readable(g.actor, game::kCameraActorAimHit + 0x48)) {
		return;
	}
	++s_said;
	const EngineAxes gun = AxesInEngine(g.aim, base, game::RotatorUnitsToRadians(heading), g_settings.worldUnitsPerMetre);
	const Vector struck = Field<Vector>(g.actor, game::kCameraActorAimHit + game::kAimHitLocation);
	BLVR_LOG("Gun: at the shot the aim's trace started %.1f units from the view's place and %.1f from the gun's sight; it %s at (%.0f %.0f "
	         "%.0f), %.1f units off the gun's line and %.1f off that line drawn from the view's place",
	         DistanceFromLine(start, base, Vector{}), DistanceFromLine(start, gun.location, Vector{}),
	         Field<void*>(g.actor, game::kCameraActorAimHit + game::kAimHitActor) != nullptr ? "struck something" : "struck nothing and ends",
	         struck.x, struck.y, struck.z, DistanceFromLine(struck, gun.location, gun.forward), DistanceFromLine(struck, base, gun.forward));
}

// The camera's aim trace (game/Sites.h, AimTrace): inside the camera's tick,
// along the aim rotation the tick has just worked out from the camera's own
// state. What it strikes is what a shot strikes, what is marked, what the
// reticle is on. While the gaze aims it runs along the gaze: the aim rotation
// is the gaze for the length of the call and the camera's own again after
// it, for the rest of the tick.
void __fastcall AimTraceHook(void* camera, void*) {
	const bool byGaze = TraceGetsGaze(g.aims && !g_settings.gazeSkipsAim && !g_settings.gazeSkipsTrace, camera, g.camera,
	                                  GetCurrentThreadId(), g.thread);
	if (!byGaze) {
		g_aimTrace(camera);
		return;
	}
	Rotator& aim = Field<Rotator>(camera, game::kCameraAimRotation);
	const Rotator found = aim;
	const bool swap = !AimHoldsGaze(camera == g_aimHeldIn, found, g_aimPut);
	if (swap) {
		aim = GazeRotation(found, g.aim);
	}
	// The trace starts at the camera's place. With the view standing nearer to
	// the figure than the camera (vr/ViewBase.h) it starts where the view
	// stands, for the length of the call: a line from further back and beside
	// would strike beside what the reticle is on. With a gun in the hand it
	// starts at the gun's sight (vr/HandGun.h, TraceStart).
	Vector& place = Field<Vector>(camera, game::kCameraLocation);
	const Vector own = place;
	const SInt32 heading = Field<Rotator>(camera, game::kCameraWorkingRotation).yaw;
	const Vector base = ViewBaseFor(own, heading);
	place = TraceStart(base, game::RotatorUnitsToRadians(heading), g.byGun, g.aim, g.head, g_settings.worldUnitsPerMetre);
	g_aimTrace(camera);
	if (g.byGun) {
		SayGunTrace(base, heading, place);
	}
	place = own;
	if (swap) {
		aim = found;
	}
}

// The interface's plane, as set.
HudPlane StagePlane() { return StagePlaneOf(g_settings); }

bool StageStands() { return g_host.stageStands != nullptr && g_host.stageStands(); }

// Where the reticle is drawn (game/Sites.h, ReticlePlace). While the gaze
// aims a shot goes where the head looks, and the reticle with it: the
// viewport's middle, which the interface draws in the middle of a plane that
// goes with the head (vr/GazeAim.h) - or, on a stage that stands in the room,
// where the head's line of sight meets that stage. Past its edge the game's
// reticle is told a place outside what the interface draws, and the plugin's
// own dot is due.
Vector* __fastcall ReticlePlaceHook(void* actor, void*, Vector* out) {
	Vector* answer = g_reticlePlace(actor, out);
	if (out == nullptr || g.camera == nullptr || g_settings.gazeSkipsReticle ||
	    !GazeAnswers(g.aims, 0, actor, g.actor, GetCurrentThreadId(), g.thread)) {
		return answer;
	}
	const Vector fraction = Field<Vector>(g.camera, game::kCameraReticleFraction);
	const Vector pixels = Field<Vector>(g.camera, game::kCameraReticlePixels);
	if (!StageStands()) {
		ReticleToMiddle(*out, fraction, pixels);
		return answer;
	}
	// Where the head's line of sight meets the stage, as a place of the
	// layer's picture (which is taller or wider than the stage where another
	// plugin lays the interface out over the whole frame).
	float across = 1.0f, down = 1.0f;
	if (g_host.stageShare != nullptr) {
		g_host.stageShare(across, down);
	}
	const StagePoint point = WithinPicture(PointOnStandingStage(StagePlane(), g.head, 0.0f, 0.0f, 1.0f), across, down);
	const bool on = OnStage(point);
	if (ReticleTo(*out, fraction, pixels, on ? point.u : -1.0f, on ? point.v : -1.0f)) {
		g_reticleOff = !on;
	}
	return answer;
}

// Where a point of the world lies in the viewport, asked by the interface
// for what it draws on that point - a mark on a person, an objective
// (game/Sites.h, WorldToViewport). The interface is on a plane that goes with
// the head, so while the gaze aims the answer is where the point lies on that
// plane as the head sees it: the mark then stands on the thing it marks.
Vector* __fastcall WorldToViewportHook(void* actor, void*, Vector* out, const Vector* world) {
	Vector* answer = g_worldToViewport(actor, out, world);
	if (out == nullptr || world == nullptr || g.camera == nullptr || g.viewport == nullptr || g_settings.marksByCamera ||
	    !GazeAnswers(g.aims, 0, actor, g.actor, GetCurrentThreadId(), g.thread)) {
		return answer;
	}
	const float width = static_cast<float>(Field<SInt32>(g.viewport, game::kViewportSizeX));
	const float height = static_cast<float>(Field<SInt32>(g.viewport, game::kViewportSizeY));
	if (!(width > 0.0f) || !(height > 0.0f)) {
		return answer;
	}
	// The head as the eyes' pictures are built on it: the camera's place and
	// heading, the head's turn and lean on top (vr/Director.cpp).
	const SInt32 heading = Field<Rotator>(g.camera, game::kCameraWorkingRotation).yaw;
	const EngineAxes head = AxesInEngine(g.head, ViewBaseFor(Field<Vector>(g.camera, game::kCameraLocation), heading),
	                                     game::RotatorUnitsToRadians(heading), g_settings.worldUnitsPerMetre);
	const Vector to = {world->x - head.location.x, world->y - head.location.y, world->z - head.location.z};
	const auto along = [&to](const Vector& axis) { return to.x * axis.x + to.y * axis.y + to.z * axis.z; };
	const StagePoint point =
		StageStands() ? PointOnStandingStage(StagePlane(), g.head, along(head.right), along(head.up), along(head.forward))
		              : PointOnStage(StagePlane(), along(head.right), along(head.up), along(head.forward));
	const Vector games = *out;
	if (MarkByHead(out->x, out->y, width, height, point)) {
		if (StageStands() && g_settings.hudMarkDepth && OnStage(point) && g_settings.worldUnitsPerMetre > 0.0f) {
			// (A point past the stage's edge has its mark held at the edge: it
			// shows a direction, not a place.)
			StagePoint told = point;
			told.u = out->x / width;
			told.v = out->y / height;
			const float metres = 1.0f / g_settings.worldUnitsPerMetre;
			NoteMark(told, along(head.right) * metres, along(head.up) * metres, along(head.forward) * metres);
		}
		g_mark.any = true;
		g_mark.world = *world;
		g_mark.games = games;
		g_mark.heads = *out;
	}
	return answer;
}

// The camera about to turn by the player's look input (game/Sites.h,
// CameraLook). With [VR] CameraUpDown=0 the up-and-down part of that input
// is taken out here while the gaze aims, for the player's own camera: the
// mouse's, the stick's, whatever they are bound to. Sideways stays the
// game's.
//
// The runtime's turn goes in here too: the camera's working heading - what
// the look step turns by the player's input - is turned by it first.
void __fastcall CameraLookHook(void* camera, void*) {
	if (GetCurrentThreadId() == g.thread && HeadOwnsPitch(g.aims, g_settings.cameraUpDown, camera, g.camera)) {
		LookInput& look = Field<LookInput>(camera, game::kCameraLookInput);
		look = WithoutPitch(look);
	}
	if (GetCurrentThreadId() == g.thread && g_turnOwed != 0 && camera != nullptr && camera == g_playersCamera) {
		Rotator& working = Field<Rotator>(camera, game::kCameraWorkingRotation);
		BLVR_LOG("Hands: the camera turns by %d of the engine's units, its heading from %d to %d", g_turnOwed, working.yaw,
		         working.yaw + g_turnOwed);
		working.yaw += g_turnOwed;
		g_turnOwed = 0;
	}
	g_cameraLook(camera);
}

// Which way the player walks (game/Sites.h, MoveDirection): the game asks
// the camera's direction for it, and gets the camera's own - the keys and
// the stick move the player by the camera, not by the head.
//
// It learns the camera's direction two ways: by asking (CameraRotationHook,
// kept from the gaze while walkQuestions counts) and from the controller's
// view rotation, which the game filled with the gaze at the tick's start
// (read: 0x00E71861; MEASURED: the one reader of that field while the player
// walks, run win-watch-walk). So the view rotation holds the camera's own
// for the length of the call, and the gaze again after it.
void __fastcall MoveDirectionHook(void* controller, void*) {
	if (GetCurrentThreadId() != g.thread) {
		g_moveDirection(controller);
		return;
	}
	++g.walkQuestions;
	const bool swap = g.aims && controller != nullptr && controller == g.controller;
	Rotator told{};
	if (swap) {
		const Rotator own = Field<Rotator>(g.camera, game::kCameraRotation);
		told = Field<Rotator>(controller, game::kControllerViewPitch);
		Field<Rotator>(controller, game::kControllerViewPitch) = own;
	}
	g_moveDirection(controller);
	if (swap) {
		Field<Rotator>(controller, game::kControllerViewPitch) = told;
	}
	--g.walkQuestions;
}

void LogGaze(void* controller, void* camera) {
	// Twice a second: where the game's camera looks (its own state), what
	// the head adds, and what the game's logic took from it a tick ago (the
	// controller's view rotation).
	static DWORD s_last = 0;
	const DWORD now = GetTickCount();
	if (now - s_last < 500) {
		return;
	}
	s_last = now;
	const Rotator own = Field<Rotator>(camera, game::kCameraRotation);
	const Rotator told = GazeRotation(own, g.aim);
	const Vector place = Field<Vector>(camera, game::kCameraLocation);
	const Vector view = ViewBaseFor(place, Field<Rotator>(camera, game::kCameraWorkingRotation).yaw);
	void* figure = g_host.viewActor != nullptr ? g_host.viewActor() : nullptr;
	const bool known = figure != nullptr && Readable(figure, game::kActorRotation + sizeof(Rotator));
	const Rotator facing = known ? Field<Rotator>(figure, game::kActorRotation) : Rotator{};
	// What the aim's trace struck in the tick before, and where that lies as
	// seen from the camera: beside the gaze when the trace runs by it. With
	// nothing struck the record's place is where the trace ended.
	char struck[160] = "is not readable";
	if (Readable(g.actor, game::kCameraActorAimHit + 0x48)) {
		const Vector at = Field<Vector>(g.actor, game::kCameraActorAimHit + game::kAimHitLocation);
		const Rotator to = DirectionTo(view, at);
		std::snprintf(struck, sizeof(struck), "%s at (%.0f %.0f %.0f), yaw %d pitch %d from where the view stands",
		              Field<void*>(g.actor, game::kCameraActorAimHit + game::kAimHitActor) != nullptr ? "struck something"
		                                                                                              : "struck nothing and ended",
		              at.x, at.y, at.z, to.yaw, to.pitch);
	}
	if (view.x != place.x || view.y != place.y || view.z != place.z) {
		const Vector at = known ? Field<Vector>(figure, game::kActorLocation) : Vector{};
		BLVR_LOG("Gaze: the view stands at (%.0f %.0f %.0f), the camera at (%.0f %.0f %.0f), the figure at (%.0f %.0f %.0f)",
		         view.x, view.y, view.z, place.x, place.y, place.z, at.x, at.y, at.z);
	}
	BLVR_LOG("Gaze: the camera at yaw %d pitch %d, place (%.0f %.0f %.0f); the game is told yaw %d pitch %d; the "
	         "controller's view is yaw %d pitch %d; the camera's actor says yaw %d pitch %d (%s), its aim rotation yaw %d pitch %d; the figure faces yaw %d%s; the aim's trace %s",
	         own.yaw, own.pitch, place.x, place.y, place.z, told.yaw, told.pitch,
	         Field<SInt32>(controller, game::kControllerViewYaw), Field<SInt32>(controller, game::kControllerViewPitch),
	         Field<Rotator>(g.actor, game::kActorRotation).yaw, Field<Rotator>(g.actor, game::kActorRotation).pitch,
	         g_gazeInActor ? "the gaze was put there" : "the camera's own",
	         Field<Rotator>(camera, game::kCameraAimRotation).yaw, Field<Rotator>(camera, game::kCameraAimRotation).pitch,
	         facing.yaw, known ? "" : " (not known)", struck);
	if (g_mark.any) {
		g_mark.any = false;
		BLVR_LOG("Marks: the last point of the game's picture the interface drew on - (%.0f %.0f %.0f) of the world; the "
		         "game's camera sees it at (%.0f, %.0f) of the viewport, the head at (%.0f, %.0f)",
		         g_mark.world.x, g_mark.world.y, g_mark.world.z, g_mark.games.x, g_mark.games.y, g_mark.heads.x, g_mark.heads.y);
	}
	char axes[256];
	int length = 0;
	for (UInt32 key = 0; key < 256 && length < static_cast<int>(sizeof(axes)) - 40; ++key) {
		if (g_axes[key].count != 0) {
			length += std::snprintf(axes + length, sizeof(axes) - static_cast<size_t>(length), " %02Xh x%u sum %.2f;", key,
			                        g_axes[key].count, g_axes[key].sum);
			g_axes[key] = AxisSeen{};
		}
	}
	if (length != 0) {
		BLVR_LOG("Axes: the game got%s (E4h, E5h: the mouse; E0h..E3h, E8h, E9h: a gamepad)", axes);
	}
}

// A key event for a test ([Debug] HoldKey, TapKeys), given to the game as
// its own input would give it.
void SendTestKey(void* viewport, UInt32 key, KeyHold::Step step, const char* how) {
	void* input = viewport != nullptr ? Field<void*>(viewport, game::kViewportInput) : nullptr;
	if (step == KeyHold::Step::None || g_causeInputEvent == nullptr || input == nullptr) {
		return;
	}
	g_sendingHold = true;
	g_causeInputEvent(viewport, input, static_cast<int>(key),
	                  step == KeyHold::Step::Press ? game::kInputActionPress : game::kInputActionRelease, 1.0f, 0, 0);
	g_sendingHold = false;
	BLVR_LOG("VR: the %s key %02Xh %s", how, key, step == KeyHold::Step::Press ? "goes down" : "comes up");
}

// With [Debug] AimLog, twice a second: the marks of the tick before, each
// with how far either eye sees it from the place told (thousandths of the
// stage).
void SayMarks() {
	static DWORD s_said = 0;
	if (!g_settings.aimLog || g_markCount == 0 || GetTickCount() - s_said < 500) {
		return;
	}
	s_said = GetTickCount();
	char text[400];
	int length = 0;
	for (UInt32 i = 0; i < g_markCount && length < static_cast<int>(sizeof(text)) - 70; ++i) {
		length += std::snprintf(text + length, sizeof(text) - static_cast<size_t>(length), " (%.3f, %.3f) left %+.1f right %+.1f;",
		                        g_marks[i].u, g_marks[i].v, g_marks[i].du[0] * 1000.0f, g_marks[i].du[1] * 1000.0f);
	}
	BLVR_LOG("Marks: %u on the standing stage in the last tick, at their points' depth -%s", g_markCount, text);
}

// Head-gaze aiming, at the start of a tick, before the game's logic
// (game/TickTap.h): whether the gaze aims this tick, and with which head -
// the pose predicted for now; the picture is rendered later in the tick with
// the pose the compositor hands out then.
void AimAtTickStart(void* viewport) {
	g.aims = false;
	g.gunKnown = false;
	g_playersCamera = nullptr;
	g_reticleOff = false;
	SayMarks();
	g_markCount = 0;
	g.thread = GetCurrentThreadId();
	g.viewport = viewport;
	g_recenterPad.OnTick();
	// The viewport's input is listened to from the first tick of a session,
	// aiming or not: the plugin's own keys come that way too.
	if (!RuntimeActive() ||
	    (g_causeInputEvent == nullptr &&
	     !mem::ReplaceVtableSlot("CauseInputEvent", *reinterpret_cast<UInt32*>(viewport), game::kViewportCauseInputEventSlot,
	                             reinterpret_cast<void*>(&CauseInputEventHook),
	                             reinterpret_cast<void**>(&g_causeInputEvent)))) {
		return;
	}
	void* controller = Field<void*>(viewport, game::kViewportActor);
	const char* why = "the viewport has no controller";
	void* camera = controller != nullptr ? CameraObjectOf(controller, why) : nullptr;
	g_playersCamera = camera;
	NoteCamera(camera);
	// The key for the view from the figure's head switches the setting, as
	// the menu would: one state, shown there too, in effect a tick on.
	if (g_firstPersonPressed.Take() && !settings::SetByPlugin("VR.FirstPerson", g_settings.firstPerson ? "0" : "1")) {
		BLVR_LOG("VR: the first-person key was pressed, but the setting could not be changed");
	}
	// Keys held or tapped for a test: pressed and let go here, as the
	// game's own input would.
	const UInt32 nowMs = GetTickCount() - g_startTick;
	SendTestKey(viewport, g_hold.key, g_hold.OnTick(nowMs), "held");
	UInt32 tapped = 0;
	const KeyHold::Step tap = g_taps.OnTick(nowMs, tapped);
	SendTestKey(viewport, tapped, tap, "tapped");
	NoteCameraObject(camera, why);
	openvr::HmdMatrix34 head;
	GazeState state;
	state.wanted = g_settings.headAim && g_cameraRotation != nullptr;
	float referenceYaw = 0.0f;
	Vec3 referencePosition;
	state.reference = g_host.reference(referenceYaw, referencePosition);
	state.playersCamera = camera != nullptr;
	state.cinematic = camera != nullptr && game::InCinematic(Field<UInt32>(controller, game::kControllerCameraFlags));
	state.onScreen = g_host.onScreen != nullptr && g_host.onScreen();
	state.headPose = state.wanted && state.reference && HeadPoseNow(0.0f, head);
	// Said whenever it changes: a report's log should show when the aim was
	// the head's and, when not, what was missing.
	static GazeRefusal s_said = GazeRefusal::Off;
	const GazeRefusal refusal = WhyNot(state);
	if (refusal != s_said) {
		s_said = refusal;
		BLVR_LOG("VR: %s", RefusalText(refusal));
	}
	if (refusal != GazeRefusal::None) {
		return;  // the aim and the mouse are the game's
	}
	g.head = RelativeTo(FromMatrix(head), referenceYaw, referencePosition);
	g.referenceYaw = referenceYaw;
	g.referencePosition = referencePosition;
	// A gun in the player's hand aims, not the head (vr/HandGun.h): its line
	// against the same reference.
	Pose gun;
	const bool byGun = GunAimNow(gun);
	g.aim = byGun ? RelativeTo(gun, referenceYaw, referencePosition) : g.head;
	g.byGun = byGun;
	static bool s_byGun = false;
	if (byGun != s_byGun) {
		s_byGun = byGun;
		BLVR_LOG(byGun ? "VR: a gun is in the hand - the game is told its camera looks along the gun"
		               : "VR: no gun in the hand - the game is told its camera looks where the head looks");
	}
	// The gun's own pose, in the hand or in its holster, for the game's
	// weapon drawn there (vr/HandWeapon.h).
	chasm::LinkGun gunState;
	Pose own;
	g.gunKnown = GameWeaponGun(gunState) && GunPose(gunState, own);
	g.gunLong = gunState.kind == chasm::kGunRifle;
	if (g.gunKnown) {
		g.gun = RelativeTo(own, referenceYaw, referencePosition);
	}
	g.actor = g_getActorCamera(controller);
	g.camera = camera;
	g.controller = controller;
	g.aims = true;
	if (g_settings.aimLog) {
		LogGaze(controller, camera);
	}
}

// A pose taken against the recenter reference, in the engine's space: on the
// place the eyes' views are built on (vr/Director.cpp) as the tick starts.
bool InEngineNow(const Pose& relative, EngineAxes& axes) {
	if (!g.aims || g.camera == nullptr) {
		return false;
	}
	const SInt32 heading = Field<Rotator>(g.camera, game::kCameraWorkingRotation).yaw;
	const Vector base = ViewBaseFor(Field<Vector>(g.camera, game::kCameraLocation), heading);
	axes = AxesInEngine(relative, base, game::RotatorUnitsToRadians(heading), g_settings.worldUnitsPerMetre);
	return true;
}

// The gun in the player's hand or holster, as its own origin and axes in the
// engine's space, on the view's place as the tick starts with it: for the
// game's weapon drawn there (vr/HandWeaponGame.h). False while the runtime
// has no such gun and while the gaze does not aim.
bool GunAxesNow(EngineAxes& axes, float& unitsPerMetre) {
	unitsPerMetre = g_settings.worldUnitsPerMetre;
	return g.gunKnown && InEngineNow(g.gun, axes);
}

// The runtime's turn for this tick, by what the player's camera is doing
// (vr/TurnHold.h): now, after the blend it is in is ended, or not at all.
SInt32 TurnNow(SInt32 asked) {
	const CameraDoing doing = DoingOf(g_playersCamera);
	void* state = doing.known ? Field<void*>(g_playersCamera, game::kCameraState) : nullptr;
	const int toKind = doing.known && doing.kind == kCameraKindBlend ? BlendTarget(state) : -1;
	SInt32 apply = 0, dropped = 0;
	const TurnStep step = g_turnHold.Step(asked, doing.known, doing.kind, toKind, apply, dropped);
	static UInt32 s_said = 0;
	if (step == TurnStep::EndBlend) {
		if (asked != 0 && s_said < 100) {
			++s_said;
			BLVR_LOG("Hands: a turn of %d of the engine's units waits - the camera blends to a state of kind %d, %.2f of the way; the blend is ended",
			         asked, toKind, Field<float>(state, game::kBlendWeight));
		}
		if (!EndBlend(state)) {
			BLVR_LOG("Hands: the camera's blend cannot be ended - its state is not writable");
		}
	} else if (step == TurnStep::DropBlocked || step == TurnStep::DropWaited) {
		BLVR_LOG("Hands: a turn of %d of the engine's units is dropped - %s (kind %d, to kind %d)", dropped,
		         step == TurnStep::DropWaited ? "the camera's blend did not end" : "the camera is not the figure's own", doing.kind, toKind);
	}
	return apply;
}

// The tick's start (game/TickTap.h): head-gaze aiming, then what the
// player's hands ask for (vr/HandInputGame.h). The stick's push is by the
// head and the game walks by its camera, so it is turned by how far the head
// looks to the right of the camera - nothing where the gaze does not aim
// (no head is taken then) or where walking follows the head anyway.
void GazeAtTickStart(void* viewport) {
	if (viewport == nullptr || viewport != g_host.mainViewport()) {
		return;  // another viewport's input update: not the player's tick
	}
	if (g_host.tickStarts != nullptr) {
		g_host.tickStarts();
	}
	AimAtTickStart(viewport);
	EngineAxes gun;
	float unitsPerMetre = 0.0f;
	const bool gunKnown = GunAxesNow(gun, unitsPerMetre);
	HandWeaponAtTickStart(FigureUnwanted(g_settings.firstPerson, g_settings.firstPersonFigure, g_follows), gunKnown, gun, unitsPerMetre,
	                      g.gunLong);
	if (g_turnOwed != 0) {
		BLVR_LOG("Hands: a turn of %d of the engine's units was not taken - the camera took no look step in that tick", g_turnOwed);
	}
	g_turnOwed = 0;
	if (!RuntimeActive()) {
		return;
	}
	const bool byCamera = g.aims && g_moveDirection != nullptr;
	void* figure = g_host.viewActor != nullptr ? g_host.viewActor() : nullptr;
	const SInt32 turn = HandInputAtTickStart(viewport, byCamera ? -YawOf(g.head) : 0.0f, figure);
	if (turn != 0 && (g_playersCamera == nullptr || g_cameraLook == nullptr)) {
		BLVR_LOG("Hands: a turn of %d of the engine's units is dropped - %s", turn,
		         g_cameraLook == nullptr ? "the camera's look step is not hooked" : "the player has no camera of their own here");
		g_turnHold.Forget();
		return;
	}
	g_turnOwed = TurnNow(turn);
}

}  // namespace

bool TrackingInEngineNow(const Pose& tracking, EngineAxes& axes) {
	return g.aims && InEngineNow(RelativeTo(tracking, g.referenceYaw, g.referencePosition), axes);
}

bool GiveKey(void* viewport, UInt32 key, bool down) {
	void* input = viewport != nullptr ? Field<void*>(viewport, game::kViewportInput) : nullptr;
	if (g_causeInputEvent == nullptr || input == nullptr) {
		return false;
	}
	g_causeInputEvent(viewport, input, static_cast<int>(key), down ? game::kInputActionPress : game::kInputActionRelease, 1.0f, 0,
	                  0);
	return true;
}

bool TakeRecenter() {
	const bool key = g_recenter.Take();
	const bool pad = g_recenterPad.Take();
	return key || pad;
}

bool TakeDumpKey() { return g_dump.Take(); }

Vector ViewBaseFor(const Vector& cameraLocation, SInt32 cameraYaw) {
	const CloserView closer{g_settings.cameraDistance, g_settings.cameraHeight, g_closerShare};
	HeadView head{g_settings.firstPerson, g_settings.firstPersonHeight, g_settings.firstPersonAhead};
	head.eyesKnown = head.on && FigureEyesNow(head.eyes);
	if (!ViewIsCloser(closer) && !head.on) {
		return cameraLocation;
	}
	void* figure = g_host.viewActor != nullptr ? g_host.viewActor() : nullptr;
	const bool known = figure != nullptr && Readable(figure, game::kActorLocation + sizeof(Vector));
	return ViewPlace(cameraLocation, game::RotatorUnitsToRadians(cameraYaw),
	                 known ? Field<Vector>(figure, game::kActorLocation) : Vector{}, known, g_follows, head, closer,
	                 g_settings.worldUnitsPerMetre);
}

bool CameraFollowsFigure() { return g_follows; }

CameraDoing CameraDoingNow() { return g_doing; }

void UpdateGazeSettings(const Settings& settings) { g_settings = settings; }

bool ReticleOffStage() { return g_reticleOff; }

UInt32 LayerMarksOfTick(render::LayerMark* out, UInt32 capacity) {
	const UInt32 count = g_markCount < capacity ? g_markCount : capacity;
	for (UInt32 i = 0; i < count; ++i) {
		out[i] = g_marks[i];
	}
	return count;
}

bool CameraOwnHeading(const Rotator& handedIn, SInt32& yaw) {
	if (!PictureStandsOnOwnHeading(g_gazeInActor, handedIn, g_gazePut)) {
		return false;
	}
	yaw = g_ownHeading;
	return true;
}

void InstallGazeHooks(const game::SiteTable& sites, const Settings& settings, const GazeHost& host) {
	g_settings = settings;
	g_host = host;
	g_recenterKey = KeyByName(settings.recenterKey);
	g_firstPersonKey = KeyByName(settings.firstPersonKey);
	if (!ParseChord(settings.recenterPad, g_recenterPad)) {
		BLVR_LOG("VR: [VR] RecenterPad=%s is not two buttons with a plus between - no recenter by gamepad",
		         settings.recenterPad);
	}
	g_dumpKey = KeyByName(settings.eyeDumpOnKey);
	g_startTick = GetTickCount();
	g_hold.key = KeyByName(settings.holdKey);
	g_hold.fromMs = settings.holdKeyAtSecond * 1000;
	g_hold.untilMs = g_hold.fromMs + settings.holdKeySeconds * 1000;
	UInt32 skipped = 0;
	g_taps.count = ParseKeyTaps(settings.tapKeys, g_taps.taps, kKeyTaps, &skipped);
	if (g_taps.count != 0 || skipped != 0) {
		BLVR_LOG("VR: %u key tap(s) for a test ([Debug] TapKeys=%s), %u entr%s left out", g_taps.count, settings.tapKeys,
		         skipped, skipped == 1 ? "y" : "ies");
	}
	// The tick's start serves the plugin's own key (the viewport's input is
	// listened to from there) and head-gaze aiming.
	g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
	if (!game::OnTickStart(sites, &GazeAtTickStart)) {
		BLVR_LOG("VR: the tick's start is not tapped - no recenter key, no head-gaze aiming");
		return;
	}
	if (settings.aimLog) {
		mem::InstallEntryDetour("JoyAxis", sites.Get(game::Site::JoyAxis), game::kJoyAxisEntry, sizeof(game::kJoyAxisEntry),
		                        reinterpret_cast<void*>(&JoyAxisHook), reinterpret_cast<void**>(&g_joyAxis));
	}
	if (!settings.headAim ||
	    !mem::InstallEntryDetour("CameraRotation", sites.Get(game::Site::CameraRotation), game::kCameraRotationEntry,
	                             sizeof(game::kCameraRotationEntry), reinterpret_cast<void*>(&CameraRotationHook),
	                             reinterpret_cast<void**>(&g_cameraRotation))) {
		return;
	}
	// The shot goes by the camera actor's rotation: without this hook the
	// gaze reaches the controller's view only.
	if (!mem::InstallEntryDetour("CameraTick", sites.Get(game::Site::CameraTick), game::kSceneNodeEntry,
	                             game::kSceneNodeEntryLength, reinterpret_cast<void*>(&CameraTickHook),
	                             reinterpret_cast<void**>(&g_cameraTick))) {
		BLVR_LOG("VR: the camera's tick is not hooked - a shot goes where the camera looks, not where the head does");
	}
	// Looking up and down is the head's alone: said where the hook that
	// keeps it so is missing.
	// Without this one a shot in the open still follows the gaze; one at
	// something near goes where the camera looks.
	if (!mem::InstallEntryDetour("AimTrace", sites.Get(game::Site::AimTrace), game::kAimTraceEntry,
	                             sizeof(game::kAimTraceEntry), reinterpret_cast<void*>(&AimTraceHook),
	                             reinterpret_cast<void**>(&g_aimTrace))) {
		BLVR_LOG("VR: the aim's trace is not reached - a shot at something near goes where the camera looks");
	}
	if (settings.hud &&
	    !mem::InstallEntryDetour("WorldToViewport", sites.Get(game::Site::WorldToViewport), game::kWorldToViewportEntry,
	                             sizeof(game::kWorldToViewportEntry), reinterpret_cast<void*>(&WorldToViewportHook),
	                             reinterpret_cast<void**>(&g_worldToViewport))) {
		BLVR_LOG("VR: the interface's view of the world is not reached - its marks stay where the game's camera sees them");
	}
	if (!mem::InstallEntryDetour("ReticlePlace", sites.Get(game::Site::ReticlePlace), game::kReticlePlaceEntry,
	                             sizeof(game::kReticlePlaceEntry), reinterpret_cast<void*>(&ReticlePlaceHook),
	                             reinterpret_cast<void**>(&g_reticlePlace))) {
		BLVR_LOG("VR: the reticle's place is not reached - the reticle is drawn above where a shot goes");
	}
	if (!mem::InstallEntryDetour("CameraLook", sites.Get(game::Site::CameraLook), game::kCameraLookEntry,
	                             sizeof(game::kCameraLookEntry), reinterpret_cast<void*>(&CameraLookHook),
	                             reinterpret_cast<void**>(&g_cameraLook))) {
		BLVR_LOG("VR: the camera's look step is not hooked - mouse and stick can still look up and down");
	}
	// Walking stays the camera's; without this hook it would follow the head,
	// which is said rather than left to be found.
	const bool walksByCamera =
		settings.gazeWalks ||
		mem::InstallEntryDetour("MoveDirection", sites.Get(game::Site::MoveDirection), game::kMoveDirectionEntry,
		                        sizeof(game::kMoveDirectionEntry), reinterpret_cast<void*>(&MoveDirectionHook),
		                        reinterpret_cast<void**>(&g_moveDirection));
	BLVR_LOG("VR: head-gaze aiming on%s", settings.gazeWalks ? " - the player walks where the head looks ([Debug] GazeWalks)"
	                                      : walksByCamera   ? ""
	                                                        : " - the player walks where the head looks: the hook that "
	                                                          "keeps walking the camera's is missing");
}

}  // namespace blvr::vr
