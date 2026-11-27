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
#include "vr/FrameHooks.h"
#include "vr/GazeAim.h"
#include "vr/HudPlacement.h"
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
using GetActorCameraFn = void*(__thiscall*)(void*);

GetEngineFn g_getEngine = nullptr;
RenderViewportFn g_renderViewport = nullptr;
SubmitViewFn g_submitView = nullptr;
SceneNodeFn g_sceneNode = nullptr;
RenderFrameFn g_renderFrame = nullptr;
VoidFn g_flipQueues = nullptr;
VoidFn g_advanceFrame = nullptr;
VoidFn g_markFlipped = nullptr;
GetActorCameraFn g_getActorCamera = nullptr;
// thiscall, the viewport in ecx; the replacement is fastcall with edx unused.
using CauseInputEventFn = int(__thiscall*)(void*, void*, int, int, float, int, int);
CauseInputEventFn g_causeInputEvent = nullptr;
// thiscall, the camera's actor in ecx, ret 4; the replacement is fastcall
// with edx unused.
using CameraRotationFn = Rotator*(__thiscall*)(void*, Rotator*);
CameraRotationFn g_cameraRotation = nullptr;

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
bool g_runtimeTried = false;

Settings g_settings;
game::GameImage g_image;
game::SiteTable g_sites;
bool g_hudHookedBefore = false;
StereoMode g_mode = StereoMode::Stereo;
DWORD g_startTick = 0;
UInt32 g_recenterKey = 0;
UInt32 g_keysLogged = 0;
KeyLatch g_recenter;

// Presents can come from another thread than the game's (a loading screen):
// one frame's work at a time.
CRITICAL_SECTION g_lock;

struct TickState {
	bool inTick = false;
	DWORD thread = 0;
	void* viewport = nullptr;
	// A tick is a row of renders, each submitting a view and presenting the
	// view of the render before it (vr/StereoPlan.h).
	bool inRender = false;        // inside one of the tick's renders
	int view = kNoEye;            // what that render submits: an eye's view, or the flush
	int shown = kNoEye;           // the eye whose picture that render presents, if any
	int previousView = kNoEye;    // what the render before submitted - kept across ticks
	UInt32 tick = 0;

	bool headValid = false;
	openvr::HmdMatrix34 headMatrix{};
	Pose headRelative;            // the head against the recenter reference
	bool referenceSet = false;
	float referenceYaw = 0.0f;
	Vec3 referencePosition;

	// Head-gaze aiming (vr/GazeAim.h), decided at each tick's start.
	bool gazeAims = false;        // the game is told its camera looks where the head looks
	Pose gazeHead;                // the head it is told, against the recenter reference
	void* gazeActor = nullptr;    // the player's camera actor
	DWORD gazeThread = 0;         // the game's thread
	bool draining = false;        // inside the render of what was queued before this eye
	bool eyeFovActive = false;    // inside SubmitView for an eye
	float eyeFov = 90.0f;
	UInt32 frameWidth = 0;        // the frame the eye's view was last submitted for
	UInt32 frameHeight = 0;
	bool flatOnPlane = false;     // a frame outside the eye render has its interface on the plane
	HudShape flatShape = HudShape::Stage;
	float pixelAspect = 1.0f;     // the last eye camera's (the camera scene, +300h)

	openvr::HmdMatrix34 submittedWith[2] = {};  // the head pose each eye's view was last submitted with
	UInt32 submittedTick[2] = {0, 0};           // and the tick that was in
	bool freshPose[2] = {false, false};         // the eye's picture is of this tick's head pose
	bool hasPicture[2] = {false, false};
	openvr::HmdMatrix34 renderedWith[2] = {};   // the pose the eye's picture was rendered with
	EyeBounds bounds[2];          // the eye's rectangle in its picture

	UInt32 dumps = 0;
	int lastSubmitError[2] = {0, 0};
	UInt32 flatFrames = 0;
};
TickState g;

// [Debug] FrameTimes: how long the tick's steps take.
struct TickTimes {
	SpanStats wait, render[3], submit, whole;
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
	BLVR_LOG("Times: %u tick(s) in %u ms - mean / worst ms: wait %.2f / %.2f, the tick's renders %.2f / %.2f, "
	         "%.2f / %.2f, %.2f / %.2f, submit %.2f / %.2f, tick's VR part %.2f / %.2f",
	         g_times.whole.count, now - g_times.lastReport, g_times.wait.MeanMs(f), g_times.wait.WorstMs(f),
	         g_times.render[0].MeanMs(f), g_times.render[0].WorstMs(f), g_times.render[1].MeanMs(f),
	         g_times.render[1].WorstMs(f), g_times.render[2].MeanMs(f), g_times.render[2].WorstMs(f),
	         g_times.submit.MeanMs(f), g_times.submit.WorstMs(f), g_times.whole.MeanMs(f), g_times.whole.WorstMs(f));
	// The compositor's side of the same: what the graphics card needed for the
	// game's frame, and whether each frame was shown once. A frame shown more
	// than once is the compositor holding the game below the display's rate.
	openvr::CompositorFrameTiming timing;
	if (LastFrameTiming(timing)) {
		BLVR_LOG("Times: the compositor - the game's frame took the graphics card %.2f ms (%.2f before the submit, %.2f "
		         "after), the compositor's own %.2f ms; the frame was shown %u time(s), %u late, %u dropped, reprojection "
		         "flags %X; %.2f ms between the game's waits",
		         timing.totalRenderGpuMs, timing.preSubmitGpuMs, timing.postSubmitGpuMs, timing.compositorRenderGpuMs,
		         timing.numFramePresents, timing.numMisPresented, timing.numDroppedFrames, timing.reprojectionFlags,
		         timing.clientFrameIntervalMs);
	}
	g_times.wait.Reset();
	for (SpanStats& render : g_times.render) {
		render.Reset();
	}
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

// The centred frustum both eyes are rendered with into a frame of this size
// (vr/EyeProjection.h).
CentredFrustum RenderedFrustum(UInt32 width, UInt32 height) {
	const HeadsetInfo& headset = Headset();
	const float shape = height > 0 ? static_cast<float>(width) * g.pixelAspect / static_cast<float>(height) : 1.0f;
	return FitToFrame(CoveringFrustum(headset.projection[0], headset.projection[1]), shape);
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

void BeginTick() {
	openvr::HmdMatrix34 head;
	g.headValid = WaitPoses(head);
	// Said once each way: without a pose the picture does not follow the
	// head, and a report's log should show that it is the tracking's doing
	// (a headset no base station sees, one in standby).
	static bool s_said = false, s_valid = false;
	if (!s_said || s_valid != g.headValid) {
		s_said = true;
		s_valid = g.headValid;
		BLVR_LOG(g.headValid ? "VR: the runtime gives a head pose (tick %u)"
		                     : "VR: the runtime gives no valid head pose (tick %u) - the picture stays where the game's "
		                       "camera looks until the headset is tracked",
		         g.tick);
	}
	// The recenter key, as the game itself got it (CauseInputEventHook).
	if (g_recenter.Take()) {
		BLVR_LOG("VR: recenter (key %02Xh, tick %u)%s", g_recenterKey, g.tick,
		         g.headValid ? "" : " - taken with the next head pose the runtime gives");
		g.referenceSet = false;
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
	g.freshPose[0] = g.freshPose[1] = false;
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
	UInt32 width = 0, height = 0;
	render::EyeTextureSize(width, height);
	for (int eye = 0; eye < 2; ++eye) {
		// What the eye sees: its rectangle of the picture.
		const PixelRect own = ToPixels(g.bounds[eye], width, height);
		char path[MAX_PATH + 40];
		_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\eye-%02u-%s.bmp", folder, g.dumps, eye == 0 ? "L" : "R");
		const bool written = g.hasPicture[eye] && render::DumpEye(eye, path, own.x, own.y, own.width, own.height);
		BLVR_LOG("VR: eye dump %u %s %s (tick %u) - %ux%u at (%u, %u) of the %ux%u picture", g.dumps,
		         eye == 0 ? "left" : "right", written ? "written" : "NOT written", g.tick, own.width, own.height, own.x,
		         own.y, width, height);
		if (written && g_settings.eyeDumpWhole) {
			_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\eye-%02u-whole-%s.bmp", folder, g.dumps, eye == 0 ? "L" : "R");
			render::DumpEye(eye, path, 0, 0, width, height);
		}
	}
	++g.dumps;
}

void SubmitEyes() {
	for (int eye = 0; eye < 2; ++eye) {
		const SubmitKind kind = PlanSubmit(g.freshPose[eye], g.hasPicture[eye]);
		if (kind == SubmitKind::Nothing) {
			continue;
		}
		const int error = SubmitEye(eye, render::EyeTexture(eye), g.bounds[eye],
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
	if (g_settings.flipAdvance) {
		g_advanceFrame();
		g_markFlipped();
	}
}

// The engine runs a tick's commands a frame late: what a tick queues (its
// game logic's updates, the view RenderViewport submits) is flipped at the
// end of the tick and run by the next tick's RenderFrame. The views of a
// tick's renders have to reach the renderer within the tick, so the flip is
// brought forward to here:
//   - the render of what was queued before runs first (in order, nothing is
//     lost); it has no view of the world in it and its present is skipped;
//   - then the flip, and the render of what this call queued.
// The main loop's own flip stays as it is. With the flip before every render
// of a tick but its first (RenderViewportHook), the queues' sides are the
// same at every tick's start, and every render runs the side the tick's game
// logic wrote.
// That brings the view's COMMANDS into the render that follows. The picture
// that render presents is still the view before (vr/StereoPlan.h).
char __cdecl RenderFrameHook(void* renderer, void* scene) {
	if (!g.inRender || GetCurrentThreadId() != g.thread) {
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
	// Whether a view's picture comes a render late follows from the game's
	// antialiasing in force (vr/StereoPlan.h).
	const UInt32 behind = g_settings.viewsBehind >= 0 ? static_cast<UInt32>(g_settings.viewsBehind != 0)
	                                                  : ViewsBehind(AppliedAntialiasing());
	static UInt32 s_behind = 2;
	if (behind != s_behind) {
		s_behind = behind;
		BLVR_LOG("VR: a render presents %s (the game's antialiasing is %d%s)",
		         behind != 0 ? "the view of the render before it - a tick is the two eyes and a flush"
		                     : "the view it submits - a tick is the two eyes",
		         AppliedAntialiasing(), g_settings.viewsBehind >= 0 ? "; set by [Debug] ViewsBehind" : "");
	}
	const TickPlan plan = PlanTick(g_mode, g.tick, behind);
	for (UInt32 i = 0; i < plan.count; ++i) {
		if (i != 0) {
			// Back to the side the tick's game logic wrote, for this render's
			// view to be queued beside it.
			Flip();
		}
		g.view = plan.views[i];
		g.shown = ShownEye(g.view, g.previousView, behind);
		g.inRender = true;
		g_renderViewport(info);
		g.inRender = false;
		g.previousView = g.view;
		const UInt64 now = Clock();
		g_times.render[i].Add(now - mark);
		mark = now;
	}
	g.view = g.shown = kNoEye;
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

// What the eyes are rendered with, once for every frame size.
void NoteFrustum(SInt32 width, SInt32 height, const CentredFrustum& rendered) {
	static SInt32 s_width = 0, s_height = 0;
	static float s_halfWidth = 0.0f;
	if (width == s_width && height == s_height && rendered.halfWidth == s_halfWidth) {
		return;
	}
	s_width = width;
	s_height = height;
	s_halfWidth = rendered.halfWidth;
	const EyeBounds left = BoundsOfEye(rendered, Headset().projection[0]);
	const EyeBounds right = BoundsOfEye(rendered, Headset().projection[1]);
	BLVR_LOG("VR: both eyes are rendered %.2f degrees across into %dx%d (half extents %.4f x %.4f); the left eye's part "
	         "is u %.4f..%.4f, v %.4f..%.4f, the right eye's u %.4f..%.4f, v %.4f..%.4f",
	         FovDegrees(rendered), width, height, rendered.halfWidth, rendered.halfHeight, left.uMin, left.uMax,
	         left.vMin, left.vMax, right.uMin, right.uMax, right.vMin, right.vMax);
}

void __cdecl SubmitViewHook(ViewInfo* info, void* views, void* renderTarget) {
	// Only the player's own view of the world becomes an eye: not a view
	// into a render target, not another viewport's, not on another thread.
	if (!g.inRender || renderTarget != nullptr || info == nullptr || info->viewport != g.viewport ||
	    GetCurrentThreadId() != g.thread) {
		g_submitView(info, views, renderTarget);
		return;
	}
	const bool anEye = g.view == openvr::kEyeLeft || g.view == openvr::kEyeRight;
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
	if (anEye) {
		g.submittedWith[g.view] = g.headMatrix;
		g.submittedTick[g.view] = g.tick;
	}
	if (g_settings.eyeCamera) {
		// The flush is a view from the head's middle: nobody is shown it.
		const Pose eye = Compose(g.headRelative, anEye ? headset.eyeToHead[g.view] : HeadMiddle());
		const EngineCamera camera = ToEngineCamera(eye, location, game::RotatorUnitsToRadians(rotation.yaw),
		                                           g_settings.worldUnitsPerMetre);
		info->location = camera.location;
		info->rotation = camera.rotation;
		if (g_settings.eyeMark == g.view) {
			// [Debug] EyeMark: this eye alone is lifted, so that its view is
			// told from the other's in the dumps.
			info->location.z += 0.5f * g_settings.worldUnitsPerMetre;
		}
	}
	g.frameWidth = static_cast<UInt32>(width > 0 ? width : 0);
	g.frameHeight = static_cast<UInt32>(height > 0 ? height : 0);
	if (g_settings.eyeProjection) {
		// A plain centred frustum, the same for both eyes, whatever the
		// viewport is set to: nothing cut out of it, nothing scaled, the field
		// of view taken as it is given. The eye's own frustum is a rectangle
		// of the picture.
		const CentredFrustum rendered = RenderedFrustum(static_cast<UInt32>(width > 0 ? width : 0),
		                                                static_cast<UInt32>(height > 0 ? height : 0));
		WriteProjection(viewport, {0, 0, 0, projection.left, projection.right, projection.top, projection.bottom,
		                           projection.fullX, projection.fullY, 0});
		g.eyeFov = FovDegrees(rendered);
		g.eyeFovActive = true;
		NoteFrustum(width, height, rendered);
	}

	g_submitView(info, views, renderTarget);

	g.eyeFovActive = false;
	WriteProjection(viewport, projection);
	info->location = location;
	info->rotation = rotation;
}

void* __fastcall SceneNodeHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                               const Rotator* rotation, float fov, float fov2, float nearPlane, float farPlane) {
	if (!g.eyeFovActive || viewport != g.viewport || !(fov > 0.0f) || GetCurrentThreadId() != g.thread) {
		return g_sceneNode(node, viewport, actor, origin, rotation, fov, fov2, nearPlane, farPlane);
	}
	// The field of view both eyes are rendered with (SubmitViewHook); the
	// second field of view keeps its ratio to the first.
	fov2 *= g.eyeFov / fov;
	if (g.view == kViewFlush && g_settings.cheapFlush) {
		// The flush is a view nobody is shown, submitted only to bring the
		// view before it out (vr/StereoPlan.h). It sees as far as its near
		// plane and a little: nothing of the world has to be drawn for it.
		farPlane = FlushFarPlane(nearPlane);
	}
	void* built = g_sceneNode(node, viewport, actor, origin, rotation, g.eyeFov, fov2, nearPlane, farPlane);
	// The engine derives the height of the frustum from the frame's shape and
	// this pixel aspect; the next frame's frustum is fitted with it.
	const float pixelAspect = Field<float>(node, game::kSceneNodePixelAspect);
	static bool s_noted = false;
	if (pixelAspect > 0.01f && (pixelAspect != g.pixelAspect || !s_noted)) {
		s_noted = true;
		BLVR_LOG("VR: the eye camera's pixel aspect is %.4f (was taken as %.4f) - its frame is %dx%d", pixelAspect,
		         g.pixelAspect, Field<SInt32>(node, game::kSceneNodeSizeX), Field<SInt32>(node, game::kSceneNodeSizeY));
		g.pixelAspect = pixelAspect;
	}
	return built;
}

HudPlane InterfacePlane() {
	HudPlane plane;
	plane.distance = g_settings.hudDistance;
	plane.widthDegrees = g_settings.hudWidth;
	plane.lowerDegrees = g_settings.hudLower;
	return plane;
}

// The interface's viewport in a frame that is not an eye's - a loading
// screen, drawn once by another thread and shown to both eyes as it is
// (FlatFrame): the interface goes where the head's middle would see the
// plane, and FlatFrame moves each eye's rectangle of the picture so that the
// eye sees it where it would see the plane (vr/HudPlacement.h). The frame's
// size is taken from the viewport found: the game's is the whole frame, and
// what a plugin cuts out of it lies in its middle.
void PlaceFlatInterface(SInt32& x, SInt32& y, SInt32& width, SInt32& height) {
	if (x < 0 || y < 0 || width <= 0 || height <= 0) {
		return;
	}
	const UInt32 frameWidth = static_cast<UInt32>(width + 2 * x), frameHeight = static_cast<UInt32>(height + 2 * y);
	const HudShape shape = ShapeFor(g_hudHookedBefore, x == 0 && y == 0);
	const HudRect rect = PlaceInterface(shape, InterfacePlane(), RenderedFrustum(frameWidth, frameHeight), frameWidth,
	                                    frameHeight, HeadMiddle());
	if (rect.width <= 0 || rect.height <= 0) {
		return;
	}
	static bool s_noted = false;
	if (!s_noted) {
		s_noted = true;
		BLVR_LOG("VR: the interface's viewport outside an eye's render (thread %lu), found as %dx%d at (%d, %d), becomes "
		         "%dx%d at (%d, %d) of the %ux%u frame - the plane as the head's middle sees it",
		         GetCurrentThreadId(), width, height, x, y, rect.width, rect.height, rect.x, rect.y, frameWidth, frameHeight);
	}
	x = rect.x;
	y = rect.y;
	width = rect.width;
	height = rect.height;
	g.flatShape = shape;
	g.flatOnPlane = true;
}

// Where the renderer is about to set the interface's viewport, inside an
// eye's render (game/Sites.h, HudViewport): the viewport becomes the place of
// the interface's plane in this eye's picture (vr/HudPlacement.h). The game
// draws its stage into whatever viewport it has, so the HUD and the menus
// come out on the plane, at its distance, whole in both eyes.
// Not changed: what the game draws over the whole stage on purpose (a fade,
// the damage overlay) now covers the plane only, and the game's markers on
// the world are placed with the game's camera - both open (docs/status.md).
void __cdecl HudViewportTap(mem::TapContext* context) {
	if (!RuntimeActive() || !g_settings.eyeProjection) {
		return;
	}
	const bool dx11 = g_image.directX11;
	SInt32& x = *reinterpret_cast<SInt32*>(context->ebp -
	                                       (dx11 ? game::kHudViewportXBelowEbp : game::kHudViewportXBelowEbpDx9));
	SInt32& y = *reinterpret_cast<SInt32*>(dx11 ? &context->edx : &context->ecx);
	SInt32& width = *reinterpret_cast<SInt32*>(dx11 ? &context->ecx : &context->eax);
	SInt32& height = *reinterpret_cast<SInt32*>(dx11 ? &context->eax : &context->edx);
	if (!g.inRender || GetCurrentThreadId() != g.thread) {
		PlaceFlatInterface(x, y, width, height);
		return;
	}
	// The interface is drawn at once, into the picture this render presents:
	// it goes where the eye whose picture that is sees the plane. A render
	// that presents no eye's picture is shown to nobody.
	if (g.shown == kNoEye || g.frameWidth == 0 || g.frameHeight == 0) {
		return;
	}
	// What stands here is the game's viewport, or what a plugin before us
	// made of it; the shape ours needs follows from that (vr/HudPlacement.h).
	const bool wholeFrame = x == 0 && y == 0 && width == static_cast<SInt32>(g.frameWidth) &&
	                        height == static_cast<SInt32>(g.frameHeight);
	const HudShape shape = ShapeFor(g_hudHookedBefore, wholeFrame);
	const HudPlane plane = InterfacePlane();
	const HudRect rect = PlaceInterface(shape, plane, RenderedFrustum(g.frameWidth, g.frameHeight), g.frameWidth,
	                                    g.frameHeight, Headset().eyeToHead[g.shown]);
	if (rect.width <= 0 || rect.height <= 0) {
		return;
	}
	// Said for every new case: the frame, the eye, what was found here.
	static UInt32 s_frame = 0;
	static SInt32 s_found[4] = {-1, -1, -1, -1};
	static int s_eyes = 0;
	const bool sameCase = s_frame == g.frameWidth * 65536u + g.frameHeight && s_found[0] == x && s_found[1] == y &&
	                      s_found[2] == width && s_found[3] == height;
	if (!sameCase) {
		s_eyes = 0;
	}
	if ((s_eyes & (1 << g.shown)) == 0) {
		s_eyes |= 1 << g.shown;
		s_frame = g.frameWidth * 65536u + g.frameHeight;
		s_found[0] = x, s_found[1] = y, s_found[2] = width, s_found[3] = height;
		BLVR_LOG("VR: the interface's viewport, found as %dx%d at (%d, %d), becomes %dx%d at (%d, %d) of the %s eye's "
		         "%ux%u frame (%s shape) - a plane %.2f m away, its stage %.0f degrees wide",
		         width, height, x, y, rect.width, rect.height, rect.x, rect.y, g.shown == 0 ? "left" : "right", g.frameWidth,
		         g.frameHeight, shape == HudShape::Frame ? "the frame's" : "the stage's", plane.distance, plane.widthDegrees);
	}
	x = rect.x;
	y = rect.y;
	width = rect.width;
	height = rect.height;
}

// A frame that was not rendered for an eye - a loading screen, a film: both
// eyes get it as it is, flat, and the compositor's beat paces it. Each eye
// gets the rectangle it would get of a rendered frame: a point of the
// picture is then in the same direction for both eyes - far away, and one
// picture rather than two. The frame's edges fall outside (open:
// docs/status.md, the interface).
void FlatFrame(void* swapChain) {
	if (!render::CaptureEye(0, swapChain) || !render::CaptureEye(1, swapChain)) {
		return;
	}
	UInt32 width = 0, height = 0;
	render::EyeTextureSize(width, height);
	// The picture's interface was drawn on the plane as the head's middle
	// sees it (PlaceFlatInterface): each eye's rectangle is moved by what
	// separates the eye's view of the plane from that.
	const bool onPlane = g.flatOnPlane;
	g.flatOnPlane = false;
	for (int eye = 0; eye < 2; ++eye) {
		if (!g_settings.eyeProjection) {
			g.bounds[eye] = EyeBounds{};
			continue;
		}
		const CentredFrustum rendered = RenderedFrustum(width, height);
		g.bounds[eye] = BoundsOfEye(rendered, Headset().projection[eye]);
		if (onPlane) {
			g.bounds[eye] = ShiftBounds(g.bounds[eye], PlaneShift(g.flatShape, InterfacePlane(), rendered, width, height,
			                                                    Headset().eyeToHead[eye]));
		}
	}
	g.hasPicture[0] = g.hasPicture[1] = true;
	g.freshPose[0] = g.freshPose[1] = true;
	SubmitEyes();
	g.freshPose[0] = g.freshPose[1] = false;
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
		// The frame of what was queued before this render: nothing to show.
		decision.skip = true;
	} else if (g.inRender && GetCurrentThreadId() == g.thread) {
		// The picture is the view of the render before this one: that eye's,
		// with the head pose that view was submitted with - or nobody's.
		const int eye = g.shown;
		if (eye != kNoEye && render::CaptureEye(eye, swapChain)) {
			g.hasPicture[eye] = true;
			g.renderedWith[eye] = g.submittedWith[eye];
			g.freshPose[eye] = g.submittedTick[eye] == g.tick;
			g.bounds[eye] = g_settings.eyeProjection
			                    ? BoundsOfEye(RenderedFrustum(g.frameWidth, g.frameHeight), Headset().projection[eye])
			                    : EyeBounds{};
		}
		decision.skip = eye == kNoEye || !GoesToMonitor(eye);
	} else {
		FlatFrame(swapChain);
	}
	LeaveCriticalSection(&g_lock);
	return decision;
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
	    SortLookEvent(g.gazeAims, action == game::kInputActionAxis, key == game::kKeyMouseY) == LookEvent::Dropped) {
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
	if (g.gazeAims && out != nullptr && actor == g.gazeActor && GetCurrentThreadId() == g.gazeThread) {
		*out = GazeRotation(*out, g.gazeHead);
	}
	return answer;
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
	const Rotator told = GazeRotation(own, g.gazeHead);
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
	if (viewport == nullptr || viewport != MainViewport()) {
		return;  // another viewport's input update: not the player's tick
	}
	g.gazeAims = false;
	g.gazeThread = GetCurrentThreadId();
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
	state.reference = g.referenceSet;
	state.playersCamera = camera != nullptr;
	state.cinematic = camera != nullptr && game::InCinematic(Field<UInt32>(controller, game::kControllerCameraFlags));
	state.headPose = state.wanted && state.reference && HeadPoseNow(0.0f, head);
	if (!GazeAims(state)) {
		return;  // the aim and the mouse are the game's
	}
	g.gazeHead = RelativeTo(FromMatrix(head), g.referenceYaw, g.referencePosition);
	g.gazeActor = g_getActorCamera(controller);
	g.gazeAims = true;
	if (g_settings.aimLog) {
		LogGaze(controller, camera);
	}
}

// The tap that gives the interface its place (HudViewportTap). Planted only
// once a runtime runs: its bytes are part of the pattern the Fusion Mod and
// the Fusion Fix find the site before it by, so a tap planted before they
// look keeps them from their own hook there - measured 2026-11-27 (run
// win-hud-plane) - and without a headset the game has to run as it does
// without BlacklistVR. By now they have looked: the first resolution change
// comes after every plugin's start.
void PlantHudTap() {
	const UInt32 site = g_sites.Get(game::Site::HudViewport);
	if (!g_settings.hud || site == 0) {
		return;
	}
	// A jump on the instruction before the site: a plugin's hook, which runs
	// before the tap and may have changed the viewport already.
	g_hudHookedBefore = *reinterpret_cast<const UInt8*>(site - game::kHudViewportBefore) == 0xE9;
	if (!mem::InstallTap("HudViewport", site, g_image.directX11 ? game::kHudViewportSite : game::kHudViewportSiteDx9,
	                     sizeof(game::kHudViewportSite), &HudViewportTap)) {
		BLVR_LOG("VR: the interface's viewport is not tapped - the interface stays where the game draws it");
		return;
	}
	BLVR_LOG("VR: the interface gets a place in the room - %s", g_hudHookedBefore
	             ? "another plugin's hook stands before the site and runs first"
	             : "nobody else is at the site");
}

// Starts the VR runtime, once: at the game's first resolution change
// (vr/FrameHooks.h) - on the game's thread, at the engine's start, before the
// device exists - or, where that hook is missing, where the renderer's
// settings are read.
bool EnsureRuntime() {
	if (!g_runtimeTried) {
		g_runtimeTried = true;
		if (StartRuntime(g_settings.openVRLibrary)) {
			render::SetPresentHandler(&OnPresent);
			PlantHudTap();
		}
	}
	return RuntimeActive();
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
	g_sites = sites;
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
	// The tick's start serves the plugin's own key (the viewport's input is
	// listened to from there) and head-gaze aiming.
	g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
	if (!game::OnTickStart(sites, &GazeAtTickStart)) {
		BLVR_LOG("VR: the tick's start is not tapped - no recenter key, no head-gaze aiming");
	} else if (settings.headAim &&
	           mem::InstallEntryDetour("CameraRotation", sites.Get(game::Site::CameraRotation), game::kCameraRotationEntry,
	                                   sizeof(game::kCameraRotationEntry), reinterpret_cast<void*>(&CameraRotationHook),
	                                   reinterpret_cast<void**>(&g_cameraRotation))) {
		BLVR_LOG("VR: head-gaze aiming on");
	}
	InstallFrameHooks(image, sites, settings, &EnsureRuntime);
}

}  // namespace blvr::vr
