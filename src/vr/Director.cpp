#include "vr/Director.h"

#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/KeyNames.h"
#include "core/Log.h"
#include "core/SpanStats.h"
#include "game/EngineLayout.h"
#include "game/Rtti.h"
#include "game/TickTap.h"
#include "platform/Paths.h"
#include "render/DeviceHook.h"
#include "render/EyeTargets.h"
#include "vr/EyeFrame.h"
#include "vr/EyeProjection.h"
#include "vr/HeadAim.h"
#include "vr/Runtime.h"
#include "vr/StereoPlan.h"
#include "vr/VrMath.h"

namespace blvr::vr {
namespace {

using game::Field;
using game::Rotator;
using game::Vector;
using game::ViewInfo;

using GetEngineFn = void*(__cdecl*)();
using RenderViewportFn = void(__cdecl*)(ViewInfo*);
using SubmitViewFn = void(__cdecl*)(ViewInfo*, void*, void*);
// thiscall, the node in ecx; the replacement is fastcall with edx unused.
using SceneNodeFn = void*(__thiscall*)(void*, void*, void*, const Vector*, const Rotator*, float, float, float, float);
using RenderFrameFn = char(__cdecl*)(void*, void*);
using VoidFn = void(__cdecl*)();
using SetResFn = int(__thiscall*)(void*, void*, int, int, int, int, int);
using GetActorCameraFn = void*(__thiscall*)(void*);

GetEngineFn g_getEngine = nullptr;
RenderViewportFn g_renderViewport = nullptr;
SubmitViewFn g_submitView = nullptr;
SceneNodeFn g_sceneNode = nullptr;
RenderFrameFn g_renderFrame = nullptr;
VoidFn g_flipQueues = nullptr;
VoidFn g_advanceFrame = nullptr;
VoidFn g_markFlipped = nullptr;
SetResFn g_setRes = nullptr;
GetActorCameraFn g_getActorCamera = nullptr;
HeadAim g_aim;
bool g_runtimeTried = false;

Settings g_settings;
game::GameImage g_image;
StereoMode g_mode = StereoMode::Stereo;
DWORD g_startTick = 0;
UInt32 g_recenterKey = 0;
KeyEdge g_recenterEdge;

// Presents can come from another thread than the game's (a loading screen):
// one frame's work at a time.
CRITICAL_SECTION g_lock;

struct TickState {
	bool inTick = false;
	DWORD thread = 0;
	void* viewport = nullptr;
	int eye = -1;                 // the eye being rendered, -1 outside
	UInt32 tick = 0;

	bool headValid = false;
	openvr::HmdMatrix34 headMatrix{};
	Pose headRelative;            // the head against the recenter reference
	bool referenceSet = false;
	float referenceYaw = 0.0f;
	Vec3 referencePosition;

	bool aimActive = false;       // the game's camera follows the head this tick
	SInt32 bodyYaw = 0;           // with aimActive: the heading the head's pose rides on
	bool draining = false;        // inside the render of what was queued before this eye
	bool eyeFovActive = false;    // inside SubmitView for an eye
	float eyeFov = 90.0f;

	bool renderedThisTick[2] = {false, false};
	bool hasPicture[2] = {false, false};
	openvr::HmdMatrix34 renderedWith[2] = {};

	UInt32 dumps = 0;
	int lastSubmitError[2] = {0, 0};
	UInt32 flatFrames = 0;
};
TickState g;

// [Debug] FrameTimes: how long the tick's steps take.
struct TickTimes {
	SpanStats wait, eye[2], submit, whole;
	UInt64 frequency = 0;
	DWORD lastReport = 0;
};
TickTimes g_times;

UInt64 Clock() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return static_cast<UInt64>(now.QuadPart);
}

void ReportTimesIfDue() {
	const DWORD now = GetTickCount();
	if (g_times.lastReport == 0) {
		g_times.lastReport = now;
	}
	if (now - g_times.lastReport < 5000) {
		return;
	}
	const UInt64 f = g_times.frequency;
	BLVR_LOG("Times: %u tick(s) in %u ms - mean / worst ms: wait %.2f / %.2f, left eye %.2f / %.2f (%u), right eye "
	         "%.2f / %.2f (%u), submit %.2f / %.2f, tick's VR part %.2f / %.2f",
	         g_times.whole.count, now - g_times.lastReport, g_times.wait.MeanMs(f), g_times.wait.WorstMs(f),
	         g_times.eye[0].MeanMs(f), g_times.eye[0].WorstMs(f), g_times.eye[0].count, g_times.eye[1].MeanMs(f),
	         g_times.eye[1].WorstMs(f), g_times.eye[1].count, g_times.submit.MeanMs(f), g_times.submit.WorstMs(f),
	         g_times.whole.MeanMs(f), g_times.whole.WorstMs(f));
	g_times.wait.Reset();
	g_times.eye[0].Reset();
	g_times.eye[1].Reset();
	g_times.submit.Reset();
	g_times.whole.Reset();
	g_times.lastReport = now;
}

// The projection fields of a viewport BlacklistVR writes for an eye.
struct ViewportProjection {
	SInt32 scaleX, scaleY, subFrustum;
	float left, right, top, bottom;
	SInt32 fullX, fullY, fovByAspect;
};

ViewportProjection ReadProjection(void* viewport) {
	return {Field<SInt32>(viewport, game::kViewportScaleX), Field<SInt32>(viewport, game::kViewportScaleY),
	        Field<SInt32>(viewport, game::kViewportSubFrustum), Field<float>(viewport, game::kViewportSubLeft),
	        Field<float>(viewport, game::kViewportSubRight), Field<float>(viewport, game::kViewportSubTop),
	        Field<float>(viewport, game::kViewportSubBottom), Field<SInt32>(viewport, game::kViewportFullX),
	        Field<SInt32>(viewport, game::kViewportFullY), Field<SInt32>(viewport, game::kViewportFovByAspect)};
}

void WriteProjection(void* viewport, const ViewportProjection& p) {
	Field<SInt32>(viewport, game::kViewportScaleX) = p.scaleX;
	Field<SInt32>(viewport, game::kViewportScaleY) = p.scaleY;
	Field<SInt32>(viewport, game::kViewportSubFrustum) = p.subFrustum;
	Field<float>(viewport, game::kViewportSubLeft) = p.left;
	Field<float>(viewport, game::kViewportSubRight) = p.right;
	Field<float>(viewport, game::kViewportSubTop) = p.top;
	Field<float>(viewport, game::kViewportSubBottom) = p.bottom;
	Field<SInt32>(viewport, game::kViewportFullX) = p.fullX;
	Field<SInt32>(viewport, game::kViewportFullY) = p.fullY;
	Field<SInt32>(viewport, game::kViewportFovByAspect) = p.fovByAspect;
}

// The player's own viewport: the client's first.
void* MainViewport() {
	void* engine = g_getEngine != nullptr ? g_getEngine() : nullptr;
	void* client = engine != nullptr ? Field<void*>(engine, game::kEngineClient) : nullptr;
	if (client == nullptr || Field<SInt32>(client, game::kClientViewportCount) <= 0) {
		return nullptr;
	}
	void** viewports = Field<void**>(client, game::kClientViewports);
	return viewports != nullptr ? viewports[0] : nullptr;
}

// Whether the recenter key went down since the last tick, with the game's own
// window in front - a key typed into another program is not the game's.
bool RecenterPressed() {
	if (g_recenterKey == 0) {
		return false;
	}
	DWORD process = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &process);
	const bool down = process == GetCurrentProcessId() && (GetAsyncKeyState(static_cast<int>(g_recenterKey)) & 0x8000) != 0;
	return g_recenterEdge.Pressed(down);
}

void BeginTick() {
	openvr::HmdMatrix34 head;
	g.headValid = WaitPoses(head);
	if (RecenterPressed()) {
		g.referenceSet = false;
		g_aim.Restart();
	}
	if (g.headValid) {
		g.headMatrix = head;
		const Pose pose = FromMatrix(head);
		if (!g.referenceSet) {
			// The first valid pose is "straight ahead": its heading and its
			// place, level - a tilted reference would tilt the world.
			g.referenceSet = true;
			g.referenceYaw = YawOf(pose);
			g.referencePosition = pose.position;
			BLVR_LOG("VR: reference taken - heading %.1f degrees, head at (%.3f %.3f %.3f) m",
			         g.referenceYaw * 57.29578f, pose.position.x, pose.position.y, pose.position.z);
		}
		g.headRelative = RelativeTo(pose, g.referenceYaw, g.referencePosition);
	}
	g.renderedThisTick[0] = g.renderedThisTick[1] = false;
}

void DumpIfDue() {
	if (g_settings.eyeDumpCount == 0 || g.dumps >= g_settings.eyeDumpCount) {
		return;
	}
	const DWORD elapsed = GetTickCount() - g_startTick;
	const DWORD due = (g_settings.eyeDumpAtSecond + g.dumps * g_settings.eyeDumpEverySeconds) * 1000;
	if (elapsed < due) {
		return;
	}
	char folder[MAX_PATH];
	if (!platform::PluginFilePath("BlacklistVR-dumps", folder, sizeof(folder))) {
		return;
	}
	CreateDirectoryA(folder, nullptr);
	for (int eye = 0; eye < 2; ++eye) {
		char path[MAX_PATH + 32];
		_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\eye-%02u-%s.bmp", folder, g.dumps, eye == 0 ? "L" : "R");
		const bool written = g.hasPicture[eye] && render::DumpEye(eye, path);
		BLVR_LOG("VR: eye dump %u %s %s (tick %u)", g.dumps, eye == 0 ? "left" : "right",
		         written ? "written" : "NOT written", g.tick);
	}
	++g.dumps;
}

void SubmitEyes() {
	for (int eye = 0; eye < 2; ++eye) {
		const SubmitKind kind = PlanSubmit(g.renderedThisTick[eye], g.hasPicture[eye]);
		if (kind == SubmitKind::Nothing) {
			continue;
		}
		const int error = SubmitEye(eye, render::EyeTexture(eye),
		                            kind == SubmitKind::WithPose ? &g.renderedWith[eye] : nullptr);
		if (error != g.lastSubmitError[eye]) {
			g.lastSubmitError[eye] = error;
			BLVR_LOG("VR: Submit of the %s eye answers %d", eye == 0 ? "left" : "right", error);
		}
	}
}

void EndTick() {
	SubmitEyes();
	DumpIfDue();
	++g.tick;
	if (QuitRequested()) {
		BLVR_LOG("VR: the runtime asks the game to quit");
	}
}

// What the game side queued becomes what the renderer runs next - the main
// loop's own calls at the end of a tick, in its order (0x0052E663, 0x0052E668,
// 0x0052E672; the statistics call between them left out).
void Flip() {
	g_flipQueues();
	g_advanceFrame();
	g_markFlipped();
}

// The engine renders a frame late: what a tick queues (its game logic's
// updates, the view RenderViewport submits) is flipped at the end of the
// tick and rendered by the next tick's RenderFrame. An eye's picture has to
// show the view this call just submitted, with the pose taken for it, so the
// flip is brought forward to here:
//   - the render of what was queued before runs first (in order, nothing is
//     lost); it has no view of the world in it and its present is skipped;
//   - then the flip, and the render of what this call queued.
// The main loop's own flip stays as it is. With the flip before every eye
// but a tick's first (RenderViewportHook), the queues' sides are the same at
// every tick's start, and both eyes are rendered from the side the tick's
// game logic wrote.
char __cdecl RenderFrameHook(void* renderer, void* scene) {
	if (g.eye < 0 || GetCurrentThreadId() != g.thread) {
		return g_renderFrame(renderer, scene);
	}
	g.draining = true;
	g_renderFrame(renderer, scene);
	g.draining = false;
	Flip();
	return g_renderFrame(renderer, scene);
}

void __cdecl RenderViewportHook(ViewInfo* info) {
	if (!RuntimeActive() || g.inTick || info == nullptr || info->viewport == nullptr ||
	    info->viewport != MainViewport()) {
		g_renderViewport(info);
		return;
	}
	EnterCriticalSection(&g_lock);
	g.inTick = true;
	g.thread = GetCurrentThreadId();
	g.viewport = info->viewport;
	const UInt64 started = Clock();
	BeginTick();
	UInt64 mark = Clock();
	g_times.wait.Add(mark - started);
	const TickPlan plan = PlanTick(g_mode, g.tick);
	for (UInt32 i = 0; i < plan.count; ++i) {
		if (i != 0) {
			// Back to the side the tick's game logic wrote, for this eye's
			// view to be queued beside it.
			Flip();
		}
		g.eye = plan.eyes[i];
		g_renderViewport(info);
		const UInt64 now = Clock();
		g_times.eye[plan.eyes[i]].Add(now - mark);
		mark = now;
	}
	g.eye = -1;
	EndTick();
	const UInt64 ended = Clock();
	g_times.submit.Add(ended - mark);
	g_times.whole.Add(ended - started);
	if (g_settings.frameTimes) {
		ReportTimesIfDue();
	}
	g.inTick = false;
	LeaveCriticalSection(&g_lock);
}

// Which classes the player's controller and the view's actor are, once for
// every new pair: the mission's, a film's and the hub's cameras differ, and a
// report's log should say which was in use.
void NoteViewClasses(void* controller, void* viewActor) {
	static const void* s_lastController = nullptr;
	static const void* s_lastActor = nullptr;
	const void* controllerClass = controller != nullptr ? *static_cast<void**>(controller) : nullptr;
	const void* actorClass = viewActor != nullptr ? *static_cast<void**>(viewActor) : nullptr;
	if (controllerClass == s_lastController && actorClass == s_lastActor) {
		return;
	}
	s_lastController = controllerClass;
	s_lastActor = actorClass;
	const char* controllerName = game::ClassNameOf(controller, g_image.base, g_image.end);
	const char* actorName = game::ClassNameOf(viewActor, g_image.base, g_image.end);
	BLVR_LOG("VR: the view's controller is %s, its view actor %s (tick %u)",
	         controllerName != nullptr ? controllerName : "(unknown)", actorName != nullptr ? actorName : "(unknown)",
	         g.tick);
}

void __cdecl SubmitViewHook(ViewInfo* info, void* views, void* renderTarget) {
	// Only the player's own view of the world becomes an eye: not a view
	// into a render target, not another viewport's, not on another thread.
	if (g.eye < 0 || renderTarget != nullptr || info == nullptr || info->viewport != g.viewport ||
	    GetCurrentThreadId() != g.thread) {
		g_submitView(info, views, renderTarget);
		return;
	}
	void* viewport = info->viewport;
	NoteViewClasses(Field<void*>(viewport, game::kViewportActor), info->viewActor);
	const Vector location = info->location;
	const Rotator rotation = info->rotation;
	const ViewportProjection projection = ReadProjection(viewport);
	const SInt32 width = Field<SInt32>(viewport, game::kViewportSizeX);
	const SInt32 height = Field<SInt32>(viewport, game::kViewportSizeY);

	const HeadsetInfo& headset = Headset();
	// The game's camera gives the place and the heading; the head adds its
	// turn, tilt and lean, the eye its offset. The game's own pitch is left
	// out: the horizon is the room's.
	if (g_settings.eyeCamera) {
		const Pose eye = Compose(g.headRelative, headset.eyeToHead[g.eye]);
		// With head-gaze aiming the game's camera already holds the head's
		// turn: the head's pose then rides on the body's heading instead.
		const SInt32 baseYaw = g.aimActive ? g.bodyYaw : rotation.yaw;
		const EngineCamera camera = ToEngineCamera(eye, location, game::RotatorUnitsToRadians(baseYaw),
		                                           g_settings.worldUnitsPerMetre);
		info->location = camera.location;
		info->rotation = camera.rotation;
	}
	if (g_settings.eyeProjection) {
		const EngineFrustum frustum = ToEngineFrustum(
			headset.projection[g.eye], height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f);
		WriteProjection(viewport, {0, 0, 1, frustum.left, frustum.right, frustum.top, frustum.bottom, width, height, 0});
		g.eyeFov = frustum.fovDegrees;
		g.eyeFovActive = true;
	}

	g_submitView(info, views, renderTarget);

	g.eyeFovActive = false;
	WriteProjection(viewport, projection);
	info->location = location;
	info->rotation = rotation;
}

void* __fastcall SceneNodeHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                               const Rotator* rotation, float fov, float fov2, float nearPlane, float farPlane) {
	if (g.eyeFovActive && viewport == g.viewport && fov > 0.0f && GetCurrentThreadId() == g.thread) {
		// The eye's frustum is cut out of this field of view (SubmitViewHook);
		// the second field of view keeps its ratio to the first.
		fov2 *= g.eyeFov / fov;
		fov = g.eyeFov;
	}
	return g_sceneNode(node, viewport, actor, origin, rotation, fov, fov2, nearPlane, farPlane);
}

// A frame that was not rendered for an eye - a loading screen, a film: both
// eyes get it as it is, flat, and the compositor's beat paces it.
void FlatFrame(void* swapChain) {
	if (!render::CaptureEye(0, swapChain) || !render::CaptureEye(1, swapChain)) {
		return;
	}
	g.hasPicture[0] = g.hasPicture[1] = true;
	g.renderedThisTick[0] = g.renderedThisTick[1] = true;
	SubmitEyes();
	g.renderedThisTick[0] = g.renderedThisTick[1] = false;
	openvr::HmdMatrix34 head;
	if (WaitPoses(head)) {
		g.headMatrix = head;
		g.renderedWith[0] = g.renderedWith[1] = head;
	}
	if (++g.flatFrames == 1) {
		BLVR_LOG("VR: a frame from outside the eye render (thread %lu) - shown flat to both eyes", GetCurrentThreadId());
	}
}

render::PresentDecision OnPresent(void* swapChain) {
	render::PresentDecision decision;
	if (!RuntimeActive()) {
		return decision;
	}
	EnterCriticalSection(&g_lock);
	// The headset paces the game; the monitor's vsync must not.
	decision.overrideInterval = true;
	decision.interval = 0;
	if (g.draining && GetCurrentThreadId() == g.thread) {
		// The frame of what was queued before this eye: nothing to show.
		decision.skip = true;
	} else if (g.eye >= 0 && GetCurrentThreadId() == g.thread) {
		if (render::CaptureEye(g.eye, swapChain)) {
			g.renderedThisTick[g.eye] = true;
			g.hasPicture[g.eye] = true;
			g.renderedWith[g.eye] = g.headMatrix;
		}
		decision.skip = !GoesToMonitor(g.eye);
	} else {
		FlatFrame(swapChain);
	}
	LeaveCriticalSection(&g_lock);
	return decision;
}

// Head-gaze aiming, at the start of a tick, before the game's logic and its
// camera update (game/TickTap.h): the camera is told where the head looks, so
// this tick's aim, crosshair and camera place already follow it. The head's
// pose is the one predicted for now; the picture is rendered later in the
// tick with the pose the compositor hands out then.
void AimAtTickStart(void* viewport) {
	if (viewport == nullptr || viewport != MainViewport()) {
		return;  // another viewport's input update: not the player's tick
	}
	g.aimActive = false;
	if (!RuntimeActive() || !g_settings.headAim || !g.referenceSet) {
		return;
	}
	void* controller = Field<void*>(viewport, game::kViewportActor);
	void* camera = controller != nullptr ? g_getActorCamera(controller) : nullptr;
	void* entity = camera != nullptr ? Field<void*>(camera, game::kCameraEntity) : nullptr;
	openvr::HmdMatrix34 head;
	if (entity == nullptr ||
	    game::IsCinematicCamera(Field<SInt32>(entity, game::kCameraEntityKind), Field<SInt32>(entity, game::kCameraEntityMode)) ||
	    !HeadPoseNow(0.0f, head)) {
		// No camera of the player's own, a film, or no pose: the camera is
		// left to the game, and aiming starts afresh when it comes back.
		g_aim.Restart();
		return;
	}
	const Pose relative = RelativeTo(FromMatrix(head), g.referenceYaw, g.referencePosition);
	const game::Rotator headAngles = ToEngineCamera(relative, {0.0f, 0.0f, 0.0f}, 0.0f, 1.0f).rotation;
	SInt32& yaw = Field<SInt32>(camera, game::kCameraYaw);
	SInt32& pitch = Field<SInt32>(camera, game::kCameraPitch);
	const AimTarget target = g_aim.Update(yaw, headAngles.yaw, headAngles.pitch);
	// The game may keep its heading unwrapped; it is moved the short way
	// round from where it stands, never set to a wrapped value.
	yaw += WrapUnits(target.cameraYaw - yaw);
	pitch = target.cameraPitch;
	g.bodyYaw = target.bodyYaw;
	g.aimActive = true;
}

// Starts the VR runtime, once: at the game's first resolution change - on the
// game's thread, at the engine's start, before the device exists - or, where
// that hook is missing, where the renderer's settings are read.
bool EnsureRuntime() {
	if (!g_runtimeTried) {
		g_runtimeTried = true;
		if (StartRuntime(g_settings.openVRLibrary)) {
			render::SetPresentHandler(&OnPresent);
		}
	}
	return RuntimeActive();
}

// The game sets its frame's size here. While VR runs the frame is the eye's:
// the headset's recommended size times the player's scale, in a window - an
// exclusive fullscreen mode of that size does not exist, and the monitor's
// picture is a by-product.
//
// The game makes its window as large as the frame, and a window cannot be
// larger than the desktop: the window comes out smaller, tells the game its
// size, and the game sets the resolution to that - from inside this very
// call. That inner call is answered without doing anything: the frame keeps
// the eye's size, whatever the window's is.
int __fastcall SetResHook(void* device, void*, void* viewport, int width, int height, int mode, int refresh,
                          int adapter) {
	if (!EnsureRuntime() || !g_settings.eyeSizedFrame) {
		return g_setRes(device, viewport, width, height, mode, refresh, adapter);
	}
	static bool s_inside = false;
	if (s_inside) {
		BLVR_LOG("VR: the game asks for %dx%d while the eye's frame is being set - left as it is", width, height);
		return 1;
	}
	const HeadsetInfo& headset = Headset();
	const FrameSize wanted = EyeFrameSize(headset.eyeWidth, headset.eyeHeight, g_settings.renderScale);
	BLVR_LOG("VR: the game asks for %dx%d in mode %d - the frame is the eye's, %ux%u in a window (scale %.2f)", width,
	         height, mode, wanted.width, wanted.height, g_settings.renderScale);
	s_inside = true;
	const int result = g_setRes(device, viewport, static_cast<int>(wanted.width), static_cast<int>(wanted.height),
	                            game::kModeWindowed, refresh, adapter);
	s_inside = false;
	return result;
}

// Where the game is about to store what it read for [l3d] Threading. With a
// runtime the renderer's threading is taken as off: one call then renders
// and presents a frame, which is what rendering once an eye needs.
void __cdecl ThreadingReadTap(mem::TapContext* context) {
	UInt32& threading = *reinterpret_cast<UInt32*>(context->ebp - 4);
	if (!EnsureRuntime()) {
		return;
	}
	BLVR_LOG("VR: on, %s - the renderer runs on the game's thread ([l3d] Threading read as %u, taken as 0)",
	         StereoModeName(g_mode), threading);
	threading = 0;
}

}  // namespace

void InstallDirector(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings) {
	g_settings = settings;
	g_image = image;
	g_startTick = GetTickCount();
	if (!settings.vrEnabled) {
		BLVR_LOG("VR: off ([VR] Enabled=0)");
		return;
	}
	g_recenterKey = KeyByName(settings.recenterKey);
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_times.frequency = static_cast<UInt64>(frequency.QuadPart);
	bool known = false;
	g_mode = StereoModeByName(settings.stereoMode, &known);
	if (!known) {
		BLVR_LOG("VR: [VR] StereoMode=%s is neither Stereo nor AER - Stereo", settings.stereoMode);
	}
	InitializeCriticalSection(&g_lock);
	g_getEngine = reinterpret_cast<GetEngineFn>(sites.Get(game::Site::GetEngine));
	g_flipQueues = reinterpret_cast<VoidFn>(sites.Get(game::Site::FlipQueues));
	g_advanceFrame = reinterpret_cast<VoidFn>(sites.Get(game::Site::AdvanceFrame));
	g_markFlipped = reinterpret_cast<VoidFn>(sites.Get(game::Site::MarkFlipped));

	const bool hooked =
		mem::InstallEntryDetour("RenderViewport", sites.Get(game::Site::RenderViewport), game::kSceneNodeEntry,
		                        game::kSceneNodeEntryLength, reinterpret_cast<void*>(&RenderViewportHook),
		                        reinterpret_cast<void**>(&g_renderViewport)) &&
		mem::InstallEntryDetour("SubmitView", sites.Get(game::Site::SubmitView), game::kSubmitViewEntry,
		                        sizeof(game::kSubmitViewEntry), reinterpret_cast<void*>(&SubmitViewHook),
		                        reinterpret_cast<void**>(&g_submitView)) &&
		mem::InstallEntryDetour("SceneNodeFov2NearFar (VR)", sites.Get(game::Site::SceneNodeFov2NearFar),
		                        game::kSceneNodeEntry, game::kSceneNodeEntryLength,
		                        reinterpret_cast<void*>(&SceneNodeHook), reinterpret_cast<void**>(&g_sceneNode)) &&
		mem::InstallEntryDetour("RenderFrame", sites.Get(game::Site::RenderFrame), game::kRenderFrameEntry,
		                        sizeof(game::kRenderFrameEntry), reinterpret_cast<void*>(&RenderFrameHook),
		                        reinterpret_cast<void**>(&g_renderFrame));
	if (!hooked) {
		BLVR_LOG("VR: a render hook is missing - the runtime is not started, the game runs flat");
		return;
	}
	// Without this tap the renderer keeps its thread and there is no VR: the
	// runtime is started from it at the latest.
	if (!mem::InstallTap("ThreadingRead", sites.Get(game::Site::ThreadingRead), game::kThreadingReadSite,
	                     sizeof(game::kThreadingReadSite), &ThreadingReadTap)) {
		g_runtimeTried = true;
		BLVR_LOG("VR: the threading tap is missing - the runtime is not started, the game runs flat");
		return;
	}
	if (settings.headAim) {
		g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
		if (game::OnTickStart(sites, &AimAtTickStart)) {
			BLVR_LOG("VR: head-gaze aiming on");
		}
	}
	mem::InstallEntryDetour("SetRes", sites.Get(game::Site::SetRes), game::kSetResEntry, sizeof(game::kSetResEntry),
	                        reinterpret_cast<void*>(&SetResHook), reinterpret_cast<void**>(&g_setRes));
}

}  // namespace blvr::vr
