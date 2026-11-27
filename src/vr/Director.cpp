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
#include "vr/HeadAim.h"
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
// The player's horizontal look input withheld from the game since the last
// tick's start, and whether the look input on its way is BlacklistVR's own.
float g_playerTurn = 0.0f;
bool g_sendingLook = false;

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
HeadAim g_aim;
bool g_runtimeTried = false;

Settings g_settings;
game::GameImage g_image;
game::SiteTable g_sites;
bool g_hudHookedBefore = false;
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
	EyeBounds viewBounds;         // the eye's rectangle in the frame being rendered
	UInt32 frameWidth = 0;        // the frame the eye's view was last submitted for
	UInt32 frameHeight = 0;
	float pixelAspect = 1.0f;     // the last eye camera's (the camera scene, +300h)

	bool renderedThisTick[2] = {false, false};
	bool hasPicture[2] = {false, false};
	openvr::HmdMatrix34 renderedWith[2] = {};
	EyeBounds bounds[2];          // the eye's rectangle in its picture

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
		const SubmitKind kind = PlanSubmit(g.renderedThisTick[eye], g.hasPicture[eye]);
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
	g.viewBounds = EyeBounds{};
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
		g.viewBounds = BoundsOfEye(rendered, headset.projection[g.eye]);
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

// Where the renderer is about to set the interface's viewport, inside an
// eye's render (game/Sites.h, HudViewport): the viewport becomes the place of
// the interface's plane in this eye's picture (vr/HudPlacement.h). The game
// draws its stage into whatever viewport it has, so the HUD and the menus
// come out on the plane, at its distance, whole in both eyes.
// Not changed: what the game draws over the whole stage on purpose (a fade,
// the damage overlay) now covers the plane only, and the game's markers on
// the world are placed with the game's camera - both open (docs/status.md).
void __cdecl HudViewportTap(mem::TapContext* context) {
	if (g.eye < 0 || GetCurrentThreadId() != g.thread || !g_settings.eyeProjection) {
		return;
	}
	if (g.frameWidth == 0 || g.frameHeight == 0) {
		return;
	}
	const bool dx11 = g_image.directX11;
	SInt32& x = *reinterpret_cast<SInt32*>(context->ebp -
	                                       (dx11 ? game::kHudViewportXBelowEbp : game::kHudViewportXBelowEbpDx9));
	SInt32& y = *reinterpret_cast<SInt32*>(dx11 ? &context->edx : &context->ecx);
	SInt32& width = *reinterpret_cast<SInt32*>(dx11 ? &context->ecx : &context->eax);
	SInt32& height = *reinterpret_cast<SInt32*>(dx11 ? &context->eax : &context->edx);
	// What stands here is the game's viewport, or what a plugin before us
	// made of it; the shape ours needs follows from that (vr/HudPlacement.h).
	const bool wholeFrame = x == 0 && y == 0 && width == static_cast<SInt32>(g.frameWidth) &&
	                        height == static_cast<SInt32>(g.frameHeight);
	const HudShape shape = ShapeFor(g_hudHookedBefore, wholeFrame);
	HudPlane plane;
	plane.distance = g_settings.hudDistance;
	plane.widthDegrees = g_settings.hudWidth;
	plane.lowerDegrees = g_settings.hudLower;
	const HudRect rect = PlaceInterface(shape, plane, RenderedFrustum(g.frameWidth, g.frameHeight), g.frameWidth,
	                                    g.frameHeight, Headset().eyeToHead[g.eye]);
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
	if ((s_eyes & (1 << g.eye)) == 0) {
		s_eyes |= 1 << g.eye;
		s_frame = g.frameWidth * 65536u + g.frameHeight;
		s_found[0] = x, s_found[1] = y, s_found[2] = width, s_found[3] = height;
		BLVR_LOG("VR: the interface's viewport, found as %dx%d at (%d, %d), becomes %dx%d at (%d, %d) of the %s eye's "
		         "%ux%u frame (%s shape) - a plane %.2f m away, its stage %.0f degrees wide",
		         width, height, x, y, rect.width, rect.height, rect.x, rect.y, g.eye == 0 ? "left" : "right", g.frameWidth,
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
	for (int eye = 0; eye < 2; ++eye) {
		g.bounds[eye] = g_settings.eyeProjection ? BoundsOfEye(RenderedFrustum(width, height), Headset().projection[eye])
		                                         : EyeBounds{};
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
			g.bounds[g.eye] = g.viewBounds;
		}
		decision.skip = !GoesToMonitor(g.eye);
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

// The player's look input on its way into the game (UWindowsViewport's
// CauseInputEvent, the viewport's virtual +78h). While the camera is steered
// (AimAtTickStart) the mouse's horizontal axis turns the body and its
// vertical axis is dropped (vr/HeadAim.h, SortLookEvent); what the steering
// sends itself, and everything while it does not steer, passes as it is.
int __fastcall CauseInputEventHook(void* viewport, void*, void* input, int key, int action, float delta, int controller,
                                   int unknown) {
	if (!g_sendingLook && viewport == g.viewport) {
		switch (SortLookEvent(g.aimActive, action == game::kInputActionAxis, key == game::kKeyMouseX,
		                      key == game::kKeyMouseY)) {
		case LookEvent::TurnsBody:
			g_playerTurn += delta;
			return 0;
		case LookEvent::Dropped:
			return 0;
		case LookEvent::Pass:
			break;
		}
	}
	return g_causeInputEvent(viewport, input, key, action, delta, controller, unknown);
}

void SendLook(void* viewport, int key, float delta) {
	void* input = Field<void*>(viewport, game::kViewportInput);
	if (input == nullptr || delta == 0.0f) {
		return;
	}
	g_sendingLook = true;
	g_causeInputEvent(viewport, input, key, game::kInputActionAxis, delta, 0, 0);
	g_sendingLook = false;
}

// Head-gaze aiming, at the start of a tick, before the game's logic and its
// camera update (game/TickTap.h): the camera is steered to where the head
// looks with look input (vr/HeadAim.h), so the aim, the crosshair and the
// camera's place follow the head. The head's pose is the one predicted for
// now; the picture is rendered later in the tick with the pose the
// compositor hands out then.
void AimAtTickStart(void* viewport) {
	if (viewport == nullptr || viewport != MainViewport()) {
		return;  // another viewport's input update: not the player's tick
	}
	const float playerTurn = g_playerTurn;
	g_playerTurn = 0.0f;
	g.aimActive = false;
	if (!RuntimeActive() || !g_settings.headAim || !g.referenceSet) {
		return;
	}
	void* controller = Field<void*>(viewport, game::kViewportActor);
	void* camera = controller != nullptr ? CameraObjectOf(controller) : nullptr;
	openvr::HmdMatrix34 head;
	if (camera == nullptr || game::InCinematic(Field<UInt32>(controller, game::kControllerCameraFlags)) ||
	    !HeadPoseNow(0.0f, head)) {
		// No camera of the player's own, a film, or no pose: the camera and
		// the mouse are left to the game, and aiming starts afresh when it
		// comes back.
		g_aim.Restart();
		return;
	}
	if (g_causeInputEvent == nullptr &&
	    !mem::ReplaceVtableSlot("CauseInputEvent", *reinterpret_cast<UInt32*>(viewport), game::kViewportCauseInputEventSlot,
	                            reinterpret_cast<void*>(&CauseInputEventHook),
	                            reinterpret_cast<void**>(&g_causeInputEvent))) {
		return;
	}
	const Pose relative = RelativeTo(FromMatrix(head), g.referenceYaw, g.referencePosition);
	const game::Rotator headAngles = ToEngineCamera(relative, {0.0f, 0.0f, 0.0f}, 0.0f, 1.0f).rotation;
	const SInt32 gameYaw = Field<SInt32>(camera, game::kCameraYaw);
	const SInt32 gamePitch = Field<SInt32>(camera, game::kCameraPitch);
	const AimStep step = g_aim.Update(gameYaw, gamePitch, headAngles.yaw, headAngles.pitch, playerTurn);
	SendLook(viewport, game::kKeyMouseX, step.lookX);
	SendLook(viewport, game::kKeyMouseY, step.lookY);
	if (g_settings.aimLog) {
		// Twice a second: where the game's camera looked, where the head
		// looks, what was sent, and what the game's answers have taught.
		static DWORD s_last = 0;
		const DWORD now = GetTickCount();
		if (now - s_last >= 500) {
			s_last = now;
			BLVR_LOG("Aim: the camera at yaw %d pitch %d, the head at yaw %d pitch %d, the body at %d, the player's turn "
			         "%.1f - sent x %.2f y %.2f (gain %.1f, %.1f)",
			         gameYaw, gamePitch, headAngles.yaw, headAngles.pitch, step.bodyYaw, playerTurn, step.lookX, step.lookY,
			         g_aim.GainX(), g_aim.GainY());
		}
	}
	g.bodyYaw = step.bodyYaw;
	g.aimActive = true;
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
	if (settings.headAim) {
		g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
		if (game::OnTickStart(sites, &AimAtTickStart)) {
			BLVR_LOG("VR: head-gaze aiming on");
		}
	}
	InstallFrameHooks(image, sites, settings, &EnsureRuntime);
}

}  // namespace blvr::vr
