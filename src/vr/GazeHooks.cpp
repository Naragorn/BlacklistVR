#include "vr/GazeHooks.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/KeyNames.h"
#include "core/Log.h"
#include "game/EngineLayout.h"
#include "game/TickTap.h"
#include "vr/GazeAim.h"
#include "vr/Runtime.h"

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

GetActorCameraFn g_getActorCamera = nullptr;
CauseInputEventFn g_causeInputEvent = nullptr;
CameraRotationFn g_cameraRotation = nullptr;
MoveDirectionFn g_moveDirection = nullptr;

Settings g_settings;
GazeHost g_host;
UInt32 g_recenterKey = 0;
UInt32 g_keysLogged = 0;
KeyLatch g_recenter;

// Head-gaze aiming as decided at the tick's start (GazeAtTickStart). All of
// it is the game's thread's.
struct GazeTick {
	bool aims = false;           // the game is told its camera looks where the head looks
	Pose head;                   // the head it is told, against the recenter reference
	void* actor = nullptr;       // the player's camera actor
	void* controller = nullptr;  // and the player's controller
	void* viewport = nullptr;    // the player's viewport
	DWORD thread = 0;            // the game's thread
	UInt32 walkQuestions = 0;    // how deep the game's thread is inside MoveDirection
};
GazeTick g;

// Whether `size` bytes at an address can be read: committed, not guarded.
bool Readable(const void* address, UInt32 size) {
	MEMORY_BASIC_INFORMATION info;
	if (address == nullptr || VirtualQuery(address, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT ||
	    (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
		return false;
	}
	const UInt32 end = reinterpret_cast<UInt32>(info.BaseAddress) + static_cast<UInt32>(info.RegionSize);
	return end - reinterpret_cast<UInt32>(address) >= size;
}

// The camera object of a player controller: the controller's camera actor
// (GetActorCamera) holds it, and it names that actor as its owner
// (game/EngineLayout.h). Anything else - no actor, memory that cannot be
// read, an object that does not point back - is no camera.
void* CameraObjectOf(void* controller) {
	void* actor = g_getActorCamera != nullptr ? g_getActorCamera(controller) : nullptr;
	if (actor == nullptr || !Readable(actor, game::kCameraActorObject + 4)) {
		return nullptr;
	}
	void* camera = Field<void*>(actor, game::kCameraActorObject);
	if (camera == nullptr || !Readable(camera, game::kCameraObjectSize) || Field<void*>(camera, game::kCameraOwner) != actor) {
		return nullptr;
	}
	return camera;
}

// The player's keys and look input on their way into the game
// (UWindowsViewport's CauseInputEvent, the viewport's virtual +78h). The
// plugin's own key is noted. While the gaze aims (GazeAtTickStart) the
// mouse's vertical axis is dropped - looking up and down is the head's alone
// (vr/GazeAim.h, SortLookEvent); everything else passes as it is.
int __fastcall CauseInputEventHook(void* viewport, void*, void* input, int key, int action, float delta, int controller,
                                   int unknown) {
	g_recenter.OnEvent(g_recenterKey, key, action, game::kInputActionPress);
	if (action != game::kInputActionAxis && g_keysLogged < g_settings.keyLog) {
		++g_keysLogged;
		DWORD process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		BLVR_LOG("Key: the game takes key %02Xh, action %d, delta %.2f, controller %d (the keyboard's own state of it: %s; "
		         "the window in front is %s)",
		         key, action, delta, controller, (GetAsyncKeyState(key & 0xFF) & 0x8000) != 0 ? "down" : "up",
		         process == GetCurrentProcessId() ? "the game's" : "another program's");
	}
	if (viewport == g.viewport &&
	    SortLookEvent(g.aims, action == game::kInputActionAxis, key == game::kKeyMouseY) == LookEvent::Dropped) {
		return 0;
	}
	return g_causeInputEvent(viewport, input, key, action, delta, controller, unknown);
}

// Where the player's camera looks, as the game's logic asks it (game/Sites.h,
// CameraRotation). While the gaze aims the answer is where the head looks:
// the camera's heading plus the head's direction (vr/GazeAim.h). The
// camera's own state is not touched.
Rotator* __fastcall CameraRotationHook(void* actor, void*, Rotator* out) {
	Rotator* answer = g_cameraRotation(actor, out);
	if (out != nullptr && GazeAnswers(g.aims, g.walkQuestions, actor, g.actor, GetCurrentThreadId(), g.thread)) {
		*out = GazeRotation(*out, g.head);
	}
	return answer;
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
		Rotator own{};
		g_cameraRotation(g.actor, &own);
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
	const Rotator told = GazeRotation(own, g.head);
	const Vector place = Field<Vector>(camera, game::kCameraLocation);
	BLVR_LOG("Gaze: the camera at yaw %d pitch %d, place (%.0f %.0f %.0f); the game is told yaw %d pitch %d; the "
	         "controller's view is yaw %d pitch %d",
	         own.yaw, own.pitch, place.x, place.y, place.z, told.yaw, told.pitch,
	         Field<SInt32>(controller, game::kControllerViewYaw), Field<SInt32>(controller, game::kControllerViewPitch));
}

// Head-gaze aiming, at the start of a tick, before the game's logic
// (game/TickTap.h): whether the gaze aims this tick, and with which head -
// the pose predicted for now; the picture is rendered later in the tick with
// the pose the compositor hands out then.
void GazeAtTickStart(void* viewport) {
	if (viewport == nullptr || viewport != g_host.mainViewport()) {
		return;  // another viewport's input update: not the player's tick
	}
	g.aims = false;
	g.thread = GetCurrentThreadId();
	g.viewport = viewport;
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
	void* camera = controller != nullptr ? CameraObjectOf(controller) : nullptr;
	openvr::HmdMatrix34 head;
	GazeState state;
	state.wanted = g_settings.headAim && g_cameraRotation != nullptr;
	float referenceYaw = 0.0f;
	Vec3 referencePosition;
	state.reference = g_host.reference(referenceYaw, referencePosition);
	state.playersCamera = camera != nullptr;
	state.cinematic = camera != nullptr && game::InCinematic(Field<UInt32>(controller, game::kControllerCameraFlags));
	state.headPose = state.wanted && state.reference && HeadPoseNow(0.0f, head);
	if (!GazeAims(state)) {
		return;  // the aim and the mouse are the game's
	}
	g.head = RelativeTo(FromMatrix(head), referenceYaw, referencePosition);
	g.actor = g_getActorCamera(controller);
	g.controller = controller;
	g.aims = true;
	if (g_settings.aimLog) {
		LogGaze(controller, camera);
	}
}

}  // namespace

bool TakeRecenter() { return g_recenter.Take(); }

void InstallGazeHooks(const game::SiteTable& sites, const Settings& settings, const GazeHost& host) {
	g_settings = settings;
	g_host = host;
	g_recenterKey = KeyByName(settings.recenterKey);
	// The tick's start serves the plugin's own key (the viewport's input is
	// listened to from there) and head-gaze aiming.
	g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
	if (!game::OnTickStart(sites, &GazeAtTickStart)) {
		BLVR_LOG("VR: the tick's start is not tapped - no recenter key, no head-gaze aiming");
		return;
	}
	if (!settings.headAim ||
	    !mem::InstallEntryDetour("CameraRotation", sites.Get(game::Site::CameraRotation), game::kCameraRotationEntry,
	                             sizeof(game::kCameraRotationEntry), reinterpret_cast<void*>(&CameraRotationHook),
	                             reinterpret_cast<void**>(&g_cameraRotation))) {
		return;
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
