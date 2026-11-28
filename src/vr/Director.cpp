#include "vr/Director.h"

#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "game/EngineLayout.h"
#include "game/Rtti.h"
#include "game/TickTap.h"
#include "platform/Paths.h"
#include "render/DeviceHook.h"
#include "render/EyeTargets.h"
#include "render/GpuTimer.h"
#include "vr/EyeFrame.h"
#include "vr/EyeProjection.h"
#include "vr/FlatScreen.h"
#include "vr/FrameHooks.h"
#include "vr/GazeHooks.h"
#include "vr/HudPlacement.h"
#include "vr/Runtime.h"
#include "vr/StereoPlan.h"
#include "vr/TickTimes.h"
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

GetEngineFn g_getEngine = nullptr;
RenderViewportFn g_renderViewport = nullptr;
SubmitViewFn g_submitView = nullptr;
SceneNodeFn g_sceneNode = nullptr;
RenderFrameFn g_renderFrame = nullptr;
VoidFn g_flipQueues = nullptr;
VoidFn g_advanceFrame = nullptr;
VoidFn g_markFlipped = nullptr;
bool g_runtimeTried = false;

Settings g_settings;
game::GameImage g_image;
game::SiteTable g_sites;
bool g_hudHookedBefore = false;
// A scene covers the game - a menu, a dialog, a loading screen (game/Sites.h,
// CoveredScenes).
bool g_covered = false;
StereoMode g_mode = StereoMode::Stereo;
DWORD g_startTick = 0;

// Presents can come from another thread than the game's (a loading screen):
// one frame's work at a time.
CRITICAL_SECTION g_lock;

struct TickState {
	bool inTick = false;
	DWORD thread = 0;
	void* viewport = nullptr;
	void* viewActor = nullptr;    // the actor the player's view was last rendered for
	void* swapChain = nullptr;    // the swap chain the tick's renders present to
	bool lastRender = false;      // inside the tick's last render
	UInt32 renderIndex = 0;       // which of the tick's renders
	UInt32 timedDumps = 0;        // eye dumps made by the clock
	UInt32 burstLeft = 0;         // eye dumps still to make after the dump key
	UInt32 burstWait = 0;         // ticks until the next of them
	// A tick is a row of renders, each submitting a view and presenting the
	// view of the render before it (vr/StereoPlan.h).
	bool inRender = false;        // inside one of the tick's renders
	int view = kNoEye;            // what that render submits: an eye's view, or the flush
	int shown = kNoEye;           // the eye whose picture that render presents, if any
	int previousView = kNoEye;    // what the render before submitted - kept across ticks
	UInt32 tick = 0;

	bool screen = false;          // this tick's picture goes to the screen in the room (vr/FlatScreen.h)
	bool headValid = false;
	openvr::HmdMatrix34 headMatrix{};
	Pose headRelative;            // the head against the recenter reference
	bool referenceSet = false;
	float referenceYaw = 0.0f;
	Vec3 referencePosition;

	bool draining = false;        // inside the render of what was queued before this eye
	bool eyeFovActive = false;    // inside SubmitView for an eye
	float eyeFov = 90.0f;
	UInt32 frameWidth = 0;        // the frame the eye's view was last submitted for
	UInt32 frameHeight = 0;
	bool flatOnPlane = false;     // a frame outside the eye render has its interface on the plane
	HudShape flatShape = HudShape::Stage;
	Vec3 flatCentre{0.0f, 0.0f, -2.0f};  // where its plane's middle was put, in the head's axes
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

TickTimes g_times;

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

// The recenter reference, for head-gaze aiming (vr/GazeHooks.h).
bool Reference(float& yaw, Vec3& position) {
	yaw = g.referenceYaw;
	position = g.referencePosition;
	return g.referenceSet;
}

// The actor the player's view was last rendered for - the player's figure.
void* ViewActor() { return g.viewActor; }

HudPlane InterfacePlane();

// Whether what covers the game goes to the screen in the room, as things
// stand now (vr/FlatScreen.h).
bool MenuOnScreen() {
	return WhatToShow(static_cast<SInt32>(g_settings.menuScreen), g_covered, ScreenReady(), g.referenceSet) == Showing::Screen;
}

// The same for a picture that is no view of the world at all (a loading
// screen, a film): nothing has to cover anything.
bool FlatOnScreen() {
	return WhatToShow(static_cast<SInt32>(g_settings.menuScreen), true, ScreenReady(), g.referenceSet) == Showing::Screen;
}

// The swap chain's back buffer on the screen in the room - its stage's part,
// ahead of the recenter reference - and black for the eyes.
void ShowOnScreen(void* swapChain) {
	UInt32 width = 0, height = 0;
	void* picture = render::CaptureScreen(swapChain);
	if (picture == nullptr || !render::ScreenTextureSize(width, height)) {
		return;
	}
	const HudPlane plane = InterfacePlane();
	ShowScreen(picture, StagePart(width, height, plane.aspect), ScreenInRoom(plane, g.referenceYaw, g.referencePosition),
	           ScreenWidthMetres(plane));
	void* black = render::BlackTexture(swapChain);
	for (int eye = 0; eye < 2 && black != nullptr; ++eye) {
		SubmitEye(eye, black, EyeBounds{}, nullptr);
	}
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
	// The recenter key, as the game itself got it (vr/GazeHooks.h).
	if (TakeRecenter()) {
		BLVR_LOG("VR: recenter (tick %u)%s", g.tick,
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
	const bool screen = MenuOnScreen();
	if (screen != g.screen) {
		g.screen = screen;
		BLVR_LOG(screen ? "VR: what covers the game is shown on the screen in the room (tick %u)"
		                : "VR: the eyes get the world again (tick %u)",
		         g.tick);
	}
	if (!g.screen) {
		HideScreen();
	}
}

void DumpEyes() {
	char folder[MAX_PATH];
	if (!platform::PluginFilePath("BlacklistVR-dumps", folder, sizeof(folder))) {
		return;
	}
	CreateDirectoryA(folder, nullptr);
	UInt32 width = 0, height = 0;
	if (g.screen && render::ScreenTextureSize(width, height)) {
		// The eyes get black: what there is to see is the screen's picture,
		// the part of it the screen shows.
		const HudRect part = StageRect(width, height, InterfacePlane().aspect);
		char path[MAX_PATH + 40];
		_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\screen-%02u.bmp", folder, g.dumps);
		const bool written = render::DumpScreen(path, static_cast<UInt32>(part.x), static_cast<UInt32>(part.y),
		                                        static_cast<UInt32>(part.width), static_cast<UInt32>(part.height));
		BLVR_LOG("VR: screen dump %u %s (tick %u) - %dx%d at (%d, %d) of the %ux%u picture", g.dumps,
		         written ? "written" : "NOT written", g.tick, part.width, part.height, part.x, part.y, width, height);
		++g.dumps;
		return;
	}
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

// The dumps asked for by time ([Debug] EyeDumpAtSecond, EyeDumpEverySeconds,
// EyeDumpCount), and a short row of them after the key of [Debug]
// EyeDumpOnKey - a shot's first third of a second.
void DumpIfDue() {
	constexpr UInt32 kBurstDumps = 4, kBurstFirst = 2, kBurstEvery = 8;
	if (TakeDumpKey()) {
		g.burstLeft = kBurstDumps;
		g.burstWait = kBurstFirst;
		BLVR_LOG("VR: the dump key (tick %u) - %u dumps follow", g.tick, kBurstDumps);
	}
	if (g.burstLeft != 0 && --g.burstWait == 0) {
		--g.burstLeft;
		g.burstWait = kBurstEvery;
		DumpEyes();
		return;
	}
	if (g_settings.eyeDumpCount == 0 || g.timedDumps >= g_settings.eyeDumpCount) {
		return;
	}
	const DWORD elapsed = GetTickCount() - g_startTick;
	const DWORD due = (g_settings.eyeDumpAtSecond + g.timedDumps * g_settings.eyeDumpEverySeconds) * 1000;
	if (elapsed < due) {
		return;
	}
	++g.timedDumps;
	DumpEyes();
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
	if (!g.screen) {
		SubmitEyes();  // the screen's tick has shown its picture where it was presented (OnPresent)
	}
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
	const UInt32 index = g.renderIndex < 3 ? g.renderIndex : 2;
	const UInt64 started = TickClock();
	g.draining = true;
	g_renderFrame(renderer, scene);
	g.draining = false;
	const UInt64 drained = TickClock();
	Flip();
	const char answer = g_renderFrame(renderer, scene);
	g_times.drain[index].Add(drained - started);
	g_times.frame[index].Add(TickClock() - drained);
	return answer;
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
	const UInt64 started = TickClock();
	BeginTick();
	UInt64 mark = TickClock();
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
	const TickPlan plan = g.screen ? PlanScreen() : PlanTick(g_mode, g.tick, behind);
	if (g_settings.cardTimes && g.swapChain != nullptr) {
		render::GpuSpanBegin(g.swapChain);
	}
	for (UInt32 i = 0; i < plan.count; ++i) {
		if (i != 0) {
			// Back to the side the tick's game logic wrote, for this render's
			// view to be queued beside it.
			Flip();
		}
		g.view = plan.views[i];
		g.shown = ShownEye(g.view, g.previousView, behind);
		g.lastRender = i + 1 == plan.count;
		g.renderIndex = i;
		g.inRender = true;
		g_renderViewport(info);
		g.inRender = false;
		g.previousView = g.view;
		const UInt64 now = TickClock();
		g_times.render[i].Add(now - mark);
		mark = now;
	}
	g.view = g.shown = kNoEye;
	EndTick();
	const UInt64 ended = TickClock();
	g_times.submit.Add(ended - mark);
	g_times.whole.Add(ended - started);
	if (g_settings.frameTimes) {
		float milliseconds = 0.0f;
		while (g_settings.cardTimes && g.swapChain != nullptr && render::GpuSpanTake(g.swapChain, milliseconds)) {
			g_times.card.Add(milliseconds);
		}
		ReportTimesIfDue(g_times);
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
	g.viewActor = info->viewActor;
	const Vector location = info->location;
	const Rotator rotation = info->rotation;
	const ViewportProjection projection = ReadProjection(viewport);
	const SInt32 width = Field<SInt32>(viewport, game::kViewportSizeX);
	const SInt32 height = Field<SInt32>(viewport, game::kViewportSizeY);
	if (g.view == kViewScreen) {
		// The screen in the room shows the game's own view of its frame, as a
		// monitor would: nothing of it is the head's. (For the one tick in
		// which the gaze may still stand in what is handed in, the heading
		// at least is the camera's own.)
		g.frameWidth = static_cast<UInt32>(width > 0 ? width : 0);
		g.frameHeight = static_cast<UInt32>(height > 0 ? height : 0);
		CameraOwnHeading(rotation, info->rotation.yaw);
		g_submitView(info, views, renderTarget);
		info->rotation = rotation;
		return;
	}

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
		// With head-gaze aiming the rotation handed in is the gaze already
		// (vr/GazeHooks.h): the picture stands on the camera's own heading.
		SInt32 heading = rotation.yaw;
		CameraOwnHeading(rotation, heading);
		const EngineCamera camera = ToEngineCamera(eye, location, game::RotatorUnitsToRadians(heading),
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

// The plane's middle in the head's axes: ahead of the head, or - for what
// covers the game - where it stands in the room (vr/HudPlacement.h).
Vec3 InterfaceCentre(const HudPlane& plane, bool covered) {
	return PlaneStands(g_settings.menuScreen != 0, covered, g.referenceSet) ? PlaneCentreInRoom(plane, g.headRelative)
	                                                                   : PlaneCentreAhead(plane);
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
	if (FlatOnScreen()) {
		// The whole picture goes to the screen in the room (FlatFrame), which
		// shows the stage's part of it: the interface is drawn there, as on a
		// monitor. A plugin before us has cut the viewport to it already, or
		// nobody has.
		if (x == 0 && y == 0) {
			const HudRect stage = StageRect(static_cast<UInt32>(width), static_cast<UInt32>(height), InterfacePlane().aspect);
			x = stage.x, y = stage.y, width = stage.width, height = stage.height;
		}
		return;
	}
	const UInt32 frameWidth = static_cast<UInt32>(width + 2 * x), frameHeight = static_cast<UInt32>(height + 2 * y);
	const HudShape shape = ShapeFor(g_hudHookedBefore, x == 0 && y == 0);
	// Such a picture is no view of the world: it stands in the room.
	const Vec3 centre = InterfaceCentre(InterfacePlane(), true);
	const HudRect rect = PlaceInterface(shape, InterfacePlane(), RenderedFrustum(frameWidth, frameHeight), frameWidth,
	                                    frameHeight, HeadMiddle(), centre);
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
	g.flatCentre = centre;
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
	if (g.view == kViewScreen) {
		// As on a monitor: the stage's part of the frame, which the screen in
		// the room shows.
		if (x == 0 && y == 0 && width == static_cast<SInt32>(g.frameWidth) && height == static_cast<SInt32>(g.frameHeight)) {
			const HudRect stage = StageRect(g.frameWidth, g.frameHeight, InterfacePlane().aspect);
			x = stage.x, y = stage.y, width = stage.width, height = stage.height;
		}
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
	                                    g.frameHeight, Headset().eyeToHead[g.shown], InterfaceCentre(plane, g_covered));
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
	if (FlatOnScreen()) {
		// On the screen in the room, where a menu is shown too: it stands
		// still, and the compositor's beat paces the picture's maker.
		g.screen = true;
		ShowOnScreen(swapChain);
		DumpIfDue();
		openvr::HmdMatrix34 head;
		if (WaitPoses(head)) {
			g.headMatrix = head;
		}
		if (++g.flatFrames == 1) {
			BLVR_LOG("VR: a frame from outside the eye render (thread %lu) - shown on the screen in the room",
			         GetCurrentThreadId());
		}
		return;
	}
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
			                                                    Headset().eyeToHead[eye], g.flatCentre));
		}
	}
	g.hasPicture[0] = g.hasPicture[1] = true;
	g.freshPose[0] = g.freshPose[1] = true;
	SubmitEyes();
	DumpIfDue();  // a dump that falls due during a loading screen shows it
	g.freshPose[0] = g.freshPose[1] = false;
	openvr::HmdMatrix34 head;
	if (WaitPoses(head)) {
		g.headMatrix = head;
		g.renderedWith[0] = g.renderedWith[1] = head;
		if (g.referenceSet) {
			// Where the head is against the reference, for the next such
			// picture's plane (PlaceFlatInterface).
			g.headRelative = RelativeTo(FromMatrix(head), g.referenceYaw, g.referencePosition);
		}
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
		g.swapChain = swapChain;
		if (g.lastRender && g_settings.cardTimes) {
			render::GpuSpanEnd(swapChain);
		}
		if (g.view == kViewScreen) {
			ShowOnScreen(swapChain);
		} else if (eye != kNoEye && render::CaptureEye(eye, swapChain)) {
			g.hasPicture[eye] = true;
			g.renderedWith[eye] = g.submittedWith[eye];
			g.freshPose[eye] = g.submittedTick[eye] == g.tick;
			g.bounds[eye] = g_settings.eyeProjection
			                    ? BoundsOfEye(RenderedFrustum(g.frameWidth, g.frameHeight), Headset().projection[eye])
			                    : EyeBounds{};
		}
		// The screen's picture is the monitor's too.
		decision.skip = g.view != kViewScreen && !GoesToMonitor(eye);
	} else {
		FlatFrame(swapChain);
	}
	LeaveCriticalSection(&g_lock);
	return decision;
}

// Whether a scene covers the game, as the interface's manager has just
// worked it out (game/Sites.h, CoveredScenes).
void __cdecl CoveredScenesTap(mem::TapContext* context) {
	const bool covered = (context->ebx & 0xFF) != 0;
	if (covered == g_covered) {
		return;
	}
	g_covered = covered;
	BLVR_LOG(covered ? "VR: a scene covers the game (a menu, a dialog, a loading screen)" : "VR: nothing covers the game");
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
	// What covers the game stands still ([VR] MenuScreen). Without the tap
	// everything goes with the head, as the HUD does.
	if (g_settings.menuScreen != 0 &&
	    !mem::InstallTap("CoveredScenes", g_sites.Get(game::Site::CoveredScenes), game::kCoveredScenesSite,
	                     sizeof(game::kCoveredScenesSite), &CoveredScenesTap)) {
		BLVR_LOG("VR: what covers the game is not known - menus go with the head as the HUD does");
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

void* PlayerFigure() { return ViewActor(); }

void InstallDirector(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings) {
	g_settings = settings;
	g_image = image;
	g_sites = sites;
	g_startTick = GetTickCount();
	if (!settings.vrEnabled) {
		BLVR_LOG("VR: off ([VR] Enabled=0)");
		return;
	}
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
	InstallGazeHooks(sites, settings, {&MainViewport, &Reference, &ViewActor, &MenuOnScreen});
	InstallFrameHooks(image, sites, settings, &EnsureRuntime);
}

}  // namespace blvr::vr
