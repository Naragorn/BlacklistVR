#include "vr/Runtime.h"

#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "platform/Paths.h"
#include "render/EyeTargets.h"
#include "vr/ReticleDot.h"
#include "vr/RuntimeChasm.h"

namespace blvr::vr {
namespace {

HMODULE g_library = nullptr;
const openvr::IVRSystemFnTable* g_system = nullptr;
const openvr::IVRCompositorFnTable* g_compositor = nullptr;
const openvr::IVROverlayFnTable* g_overlay = nullptr;
// What the runtime draws itself, into each eye from the head's pose of the
// moment: the screen for what covers the game, the interface's layer, the
// plugin's own reticle. After a few pictures refused in a row one is given
// up for the session: what would go to it stays in the eyes' pictures, rather
// than the player sitting before nothing.
struct RoomOverlay {
	const char* what = "";
	openvr::VROverlayHandle handle = openvr::kOverlayHandleInvalid;
	bool shown = false;
	UInt32 refusals = 0;
	int lastError = 0;
};
RoomOverlay g_screen{"the screen in the room"};
RoomOverlay g_layer{"the interface's layer in the room"};
RoomOverlay g_dot{"the plugin's reticle"};
constexpr UInt32 kRefusalsAllowed = 5;
HeadsetInfo g_headset;
bool g_active = false;
RuntimeKind g_kind = RuntimeKind::OpenVR;

template <typename Fn>
Fn Resolve(const char* name) {
	return reinterpret_cast<Fn>(GetProcAddress(g_library, name));
}

// A plain file name: letters, digits, '_', '-', '.', ending in ".dll". The
// configured name is joined to the plugin's folder and must not leave it.
bool PlainDllName(const char* name) {
	const size_t length = std::strlen(name);
	if (length < 5 || _stricmp(name + length - 4, ".dll") != 0) {
		return false;
	}
	for (size_t i = 0; i < length; ++i) {
		const char c = name[i];
		const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		                   c == '_' || c == '-' || c == '.';
		if (!plain || (c == '.' && name[i + 1] == '.')) {
			return false;
		}
	}
	return true;
}

bool LoadClientLibrary(const char* configured) {
	const bool standIn = configured != nullptr && configured[0] != '\0' && _stricmp(configured, "openvr_api.dll") != 0;
	const char* name = standIn ? configured : "openvr_api.dll";
	if (standIn && !PlainDllName(name)) {
		BLVR_LOG("OpenVR: [Debug] OpenVRLibrary=%s is not a plain DLL name - nothing loaded, the game runs flat", name);
		return false;
	}
	char path[MAX_PATH];
	if (platform::PluginFilePath(name, path, sizeof(path))) {
		g_library = LoadLibraryA(path);
	}
	if (g_library == nullptr && !standIn) {
		g_library = LoadLibraryA(name);
	}
	if (g_library == nullptr) {
		BLVR_LOG("OpenVR: %s not found beside BlacklistVR.asi (error %lu) - the game runs flat", name, GetLastError());
		return false;
	}
	if (standIn) {
		BLVR_LOG("OpenVR: [Debug] OpenVRLibrary=%s loaded in place of openvr_api.dll - a stand-in runtime", name);
	}
	return true;
}

void ReadHeadset() {
	g_system->GetRecommendedRenderTargetSize(&g_headset.eyeWidth, &g_headset.eyeHeight);
	int error = 0;
	g_headset.displayHz = g_system->GetFloatTrackedDeviceProperty(openvr::kTrackedDeviceIndexHmd,
	                                                              openvr::kPropDisplayFrequency, &error);
	g_system->GetStringTrackedDeviceProperty(openvr::kTrackedDeviceIndexHmd, openvr::kPropModelNumber,
	                                         g_headset.model, sizeof(g_headset.model), &error);
	for (int eye = 0; eye < 2; ++eye) {
		RawProjection& raw = g_headset.projection[eye];
		g_system->GetProjectionRaw(eye, &raw.left, &raw.right, &raw.top, &raw.bottom);
		const openvr::HmdMatrix34 toHead = g_system->GetEyeToHeadTransform(eye);
		g_headset.eyeToHead[eye] = FromMatrix(toHead);
		const Pose& pose = g_headset.eyeToHead[eye];
		BLVR_LOG("OpenVR: %s eye raw projection left=%.4f right=%.4f top=%.4f bottom=%.4f, in the head at "
		         "(%.4f %.4f %.4f) m, its right axis (%.4f %.4f %.4f)",
		         eye == 0 ? "left" : "right", raw.left, raw.right, raw.top, raw.bottom, pose.position.x,
		         pose.position.y, pose.position.z, pose.right.x, pose.right.y, pose.right.z);
	}
	BLVR_LOG("OpenVR: headset '%s', %ux%u an eye recommended, %.1f Hz", g_headset.model, g_headset.eyeWidth,
	         g_headset.eyeHeight, g_headset.displayHz);
}

bool Ready(const RoomOverlay& overlay) {
	return g_overlay != nullptr && overlay.handle != openvr::kOverlayHandleInvalid && overlay.refusals < kRefusalsAllowed;
}

// One overlay. `flag`: how the runtime is to take the picture's alpha, or 0.
// `sortOrder`: which lies over which where two are shown at one place.
bool Make(RoomOverlay& overlay, const char* key, const char* name, int flag, UInt32 sortOrder) {
	if (g_overlay == nullptr) {
		return false;
	}
	const int made = g_overlay->CreateOverlay(key, name, &overlay.handle);
	if (made != openvr::kOverlayErrorNone || overlay.handle == openvr::kOverlayHandleInvalid) {
		overlay.handle = openvr::kOverlayHandleInvalid;
		BLVR_LOG("OpenVR: %s is refused (overlay error %d)", overlay.what, made);
		return false;
	}
	const int flagged = flag != 0 ? g_overlay->SetOverlayFlag(overlay.handle, flag, true) : 0;
	if (g_overlay->SetOverlaySortOrder != nullptr) {
		g_overlay->SetOverlaySortOrder(overlay.handle, sortOrder);
	}
	BLVR_LOG("OpenVR: %s is there (an overlay; its flag %08X answers %d)", overlay.what, static_cast<UInt32>(flag), flagged);
	return true;
}

// The screen and the layer, made at the start. Without the overlay table, or
// where the runtime refuses, there is none, and what would go to it stays in
// the eyes' pictures.
void MakeOverlays(openvr::VR_GetGenericInterfaceFn getInterface) {
	int error = 0;
	g_overlay = static_cast<const openvr::IVROverlayFnTable*>(getInterface(openvr::kIVROverlayFnTableVersion, &error));
	if (g_overlay == nullptr || g_overlay->CreateOverlay == nullptr) {
		g_overlay = nullptr;
		BLVR_LOG("OpenVR: the runtime has no %s (error %d) - no screen and no layer in the room",
		         openvr::kIVROverlayFnTableVersion, error);
		return;
	}
	// The screen's picture is a copy of the game's frame: its alpha is
	// whatever the game left there. The layer's is the interface on a frame
	// emptied to transparent: its colours are multiplied by its alpha already.
	Make(g_screen, "blacklistvr.screen", "BlacklistVR Screen", openvr::kOverlayFlagIgnoreTextureAlpha, 0);
	Make(g_layer, "blacklistvr.hud", "BlacklistVR HUD", openvr::kOverlayFlagIsPremultiplied, 1);
}

void Hide(RoomOverlay& overlay) {
	if (Ready(overlay) && overlay.shown) {
		g_overlay->HideOverlay(overlay.handle);
	}
	overlay.shown = false;
}

// After the runtime was handed the overlay's picture: shown if it took it,
// the answer logged when it changes, refusals counted.
int Settle(RoomOverlay& overlay, int error) {
	if (error == openvr::kOverlayErrorNone && !overlay.shown) {
		error = g_overlay->ShowOverlay(overlay.handle);
		overlay.shown = error == openvr::kOverlayErrorNone;
	}
	if (error != overlay.lastError) {
		overlay.lastError = error;
		BLVR_LOG("OpenVR: %s answers %d", overlay.what, error);
	}
	overlay.refusals = error == openvr::kOverlayErrorNone ? 0 : overlay.refusals + 1;
	if (overlay.refusals == kRefusalsAllowed) {
		BLVR_LOG("OpenVR: the runtime refused the picture of %s %u times in a row - given up for this session; what would "
		         "go to it stays in the eyes' pictures",
		         overlay.what, kRefusalsAllowed);
		g_overlay->HideOverlay(overlay.handle);
		overlay.shown = false;
	}
	return error;
}

int Show(RoomOverlay& overlay, void* sharedHandle, const EyeBounds& part, const Pose& inRoom, float widthMetres) {
	if (!Ready(overlay) || sharedHandle == nullptr) {
		return -1;
	}
	const openvr::HmdMatrix34 place = ToMatrix(inRoom);
	const openvr::VRTextureBounds bounds{part.uMin, part.vMin, part.uMax, part.vMax};
	openvr::Texture texture{};
	texture.handle = sharedHandle;
	texture.type = openvr::kTextureTypeDxgiSharedHandle;
	texture.colorSpace = openvr::kColorSpaceGamma;
	g_overlay->SetOverlayWidthInMeters(overlay.handle, widthMetres);
	g_overlay->SetOverlayTextureBounds(overlay.handle, &bounds);
	g_overlay->SetOverlayTransformAbsolute(overlay.handle, openvr::kTrackingUniverseSeated, &place);
	return Settle(overlay, g_overlay->SetOverlayTexture(overlay.handle, &texture));
}

}  // namespace

// With the framework's runtime the screen and the layer are not overlays
// placed here: their pictures go into its HUD texture, and it places them
// (vr/RuntimeChasm.h, NoteInterface). The pictures are taken as textures of
// the game's device, not by their share handles.
bool ScreenReady() { return g_kind == RuntimeKind::Chasm ? g_active : Ready(g_screen); }

int ShowScreen(void* sharedHandle, const EyeBounds& part, const Pose& inRoom, float widthMetres) {
	if (g_kind == RuntimeKind::Chasm) {
		return chasm::NoteInterface(render::ScreenTexture(), part, true) ? 0 : -1;
	}
	return Show(g_screen, sharedHandle, part, inRoom, widthMetres);
}

void HideScreen() {
	if (g_kind == RuntimeKind::Chasm) {
		chasm::DropInterface(true);
		return;
	}
	Hide(g_screen);
}

bool LayerReady() { return g_kind == RuntimeKind::Chasm ? g_active : Ready(g_layer); }

bool LayerTakesPair() { return g_kind != RuntimeKind::Chasm; }

int ShowLayer(void* sharedHandle, const EyeBounds& part, const Pose& inRoom, float widthMetres, bool sideBySide) {
	if (g_kind == RuntimeKind::Chasm) {
		return chasm::NoteInterface(render::LayerTexture(), part, false) ? 0 : -1;
	}
	static bool s_sideBySide = false;
	if (Ready(g_layer) && sideBySide != s_sideBySide) {
		s_sideBySide = sideBySide;
		const int flagged = g_overlay->SetOverlayFlag(g_layer.handle, openvr::kOverlayFlagSideBySideParallel, sideBySide);
		BLVR_LOG("OpenVR: %s %s (its flag answers %d)", g_layer.what,
		         sideBySide ? "gets a picture for each eye, side by side" : "gets one picture for both eyes again", flagged);
	}
	return Show(g_layer, sharedHandle, part, inRoom, widthMetres);
}

void HideLayer() {
	if (g_kind == RuntimeKind::Chasm) {
		chasm::DropInterface(false);
		return;
	}
	Hide(g_layer);
}

void ShowDot(bool show, float distance) {
	if (!show) {
		Hide(g_dot);
		return;
	}
	if (g_overlay == nullptr || g_overlay->SetOverlayRaw == nullptr ||
	    g_overlay->SetOverlayTransformTrackedDeviceRelative == nullptr) {
		return;
	}
	static bool s_tried = false;
	if (!s_tried) {
		s_tried = true;
		// Its picture is drawn here, once, and handed over from memory.
		static UInt8 s_pixels[kReticleDotSide * kReticleDotSide * 4];
		FillReticleDot(s_pixels, kReticleDotSide);
		if (Make(g_dot, "blacklistvr.reticle", "BlacklistVR Reticle", 0, 2)) {
			const int raw = g_overlay->SetOverlayRaw(g_dot.handle, s_pixels, kReticleDotSide, kReticleDotSide, 4);
			if (raw != openvr::kOverlayErrorNone) {
				BLVR_LOG("OpenVR: %s takes no picture (overlay error %d) - none this session", g_dot.what, raw);
				g_dot.handle = openvr::kOverlayHandleInvalid;
			}
		}
	}
	if (!Ready(g_dot)) {
		return;
	}
	static float s_distance = 0.0f;
	if (distance != s_distance) {
		s_distance = distance;
		Pose ahead;
		ahead.position = {0.0f, 0.0f, -distance};
		const openvr::HmdMatrix34 place = ToMatrix(ahead);
		g_overlay->SetOverlayWidthInMeters(g_dot.handle, ReticleDotWidth(distance));
		g_overlay->SetOverlayTransformTrackedDeviceRelative(g_dot.handle, openvr::kTrackedDeviceIndexHmd, &place);
	}
	if (!g_dot.shown) {
		Settle(g_dot, openvr::kOverlayErrorNone);
	}
}

bool StartRuntime(const char* runtime, const char* library) {
	if (g_active) {
		return true;
	}
	bool known = false;
	const RuntimeKind kind = RuntimeKindByName(runtime, &known);
	if (!known) {
		BLVR_LOG("VR: [VR] Runtime=%s is neither OpenVR nor Chasm - OpenVR", runtime != nullptr ? runtime : "");
	}
	if (kind == RuntimeKind::Chasm) {
		// No overlays there: the screen's and the layer's pictures go into the
		// runtime's HUD texture (ShowScreen, ShowLayer).
		g_active = chasm::Start(g_headset);
		if (g_active) {
			g_kind = RuntimeKind::Chasm;
		}
		return g_active;
	}
	if (!LoadClientLibrary(library)) {
		return false;
	}
	const auto init = Resolve<openvr::VR_InitInternalFn>("VR_InitInternal");
	const auto getInterface = Resolve<openvr::VR_GetGenericInterfaceFn>("VR_GetGenericInterface");
	const auto describe = Resolve<openvr::VR_GetVRInitErrorAsEnglishDescriptionFn>("VR_GetVRInitErrorAsEnglishDescription");
	if (init == nullptr || getInterface == nullptr) {
		BLVR_LOG("OpenVR: the library lacks VR_InitInternal or VR_GetGenericInterface - the game runs flat");
		return false;
	}
	int error = 0;
	init(&error, openvr::kApplicationScene);
	if (error != openvr::kInitErrorNone) {
		BLVR_LOG("OpenVR: no VR session (error %d: %s) - the game runs flat", error,
		         describe != nullptr ? describe(error) : "?");
		return false;
	}
	g_system = static_cast<const openvr::IVRSystemFnTable*>(getInterface(openvr::kIVRSystemFnTableVersion, &error));
	if (g_system == nullptr) {
		BLVR_LOG("OpenVR: the runtime has no %s (error %d) - the game runs flat", openvr::kIVRSystemFnTableVersion, error);
		return false;
	}
	g_compositor = static_cast<const openvr::IVRCompositorFnTable*>(
		getInterface(openvr::kIVRCompositorFnTableVersion, &error));
	if (g_compositor == nullptr) {
		BLVR_LOG("OpenVR: the runtime has no %s (error %d) - the game runs flat", openvr::kIVRCompositorFnTableVersion, error);
		return false;
	}
	// Seated: the game is played sitting, with gamepad or mouse and keyboard,
	// and the recenter reference is BlacklistVR's own anyway.
	g_compositor->SetTrackingSpace(openvr::kTrackingUniverseSeated);
	ReadHeadset();
	if (g_headset.eyeWidth == 0 || g_headset.eyeHeight == 0) {
		BLVR_LOG("OpenVR: the runtime recommends no eye size - the game runs flat");
		return false;
	}
	MakeOverlays(getInterface);
	g_active = true;
	return true;
}

bool RuntimeActive() { return g_active; }

RuntimeKind ActiveRuntime() { return g_kind; }

const HeadsetInfo& Headset() { return g_headset; }

bool WaitPoses(openvr::HmdMatrix34& head) {
	if (g_kind == RuntimeKind::Chasm) {
		return chasm::WaitHead(head);
	}
	openvr::TrackedDevicePose poses[openvr::kMaxTrackedDeviceCount];
	const int error = g_compositor->WaitGetPoses(poses, openvr::kMaxTrackedDeviceCount, nullptr, 0);
	if (error != openvr::kCompositorErrorNone) {
		static int s_lastError = 0;
		if (error != s_lastError) {
			s_lastError = error;
			BLVR_LOG("OpenVR: WaitGetPoses answers %d", error);
		}
	}
	const openvr::TrackedDevicePose& hmd = poses[openvr::kTrackedDeviceIndexHmd];
	if (!hmd.poseIsValid) {
		return false;
	}
	head = hmd.deviceToAbsoluteTracking;
	return true;
}

bool HeadPoseNow(float secondsFromNow, openvr::HmdMatrix34& head) {
	if (g_kind == RuntimeKind::Chasm) {
		// The runtime's frames carry the head as predicted for when they show.
		return chasm::HeadNow(head);
	}
	openvr::TrackedDevicePose poses[1];
	g_system->GetDeviceToAbsoluteTrackingPose(openvr::kTrackingUniverseSeated, secondsFromNow, poses, 1);
	if (!poses[0].poseIsValid) {
		return false;
	}
	head = poses[0].deviceToAbsoluteTracking;
	return true;
}

int SubmitEye(int eye, void* texture, const EyeBounds& bounds, const openvr::HmdMatrix34* renderedWith) {
	if (g_kind == RuntimeKind::Chasm) {
		chasm::NoteEye(eye, texture, bounds, renderedWith);
		return 0;
	}
	openvr::VRTextureWithPose submitted{};
	submitted.texture.handle = texture;
	submitted.texture.type = openvr::kTextureTypeDirectX;
	// The game's frame is 8 bits a channel with the display's gamma in it.
	submitted.texture.colorSpace = openvr::kColorSpaceGamma;
	int flags = openvr::kSubmitDefault;
	if (renderedWith != nullptr) {
		submitted.deviceToAbsoluteTracking = *renderedWith;
		flags = openvr::kSubmitTextureWithPose;
	}
	// The bounds' v runs from the texture's top row, as Direct3D's does: read
	// for overlays ("UV Min is the upper left corner", Valve's wiki on
	// IVROverlay::SetOverlayTextureBounds), taken to hold for Submit -
	// UNVERIFIED in a headset.
	const openvr::VRTextureBounds part{bounds.uMin, bounds.vMin, bounds.uMax, bounds.vMax};
	return g_compositor->Submit(eye, &submitted.texture, &part, flags);
}

void FinishSubmit(const FrameReport& report) {
	if (g_kind == RuntimeKind::Chasm) {
		chasm::Finish(report, g_headset);
	}
}

bool RuntimeHands(chasm::LinkHands& hands, float& turnTotal) {
	return g_kind == RuntimeKind::Chasm && g_active && chasm::Hands(hands, turnTotal);
}

void NoteTurnApplied(float total) {
	if (g_kind == RuntimeKind::Chasm) {
		chasm::NoteTurnApplied(total);
	}
}

bool RuntimeMenuPart(PixelRect& part) { return g_kind == RuntimeKind::Chasm && g_active && chasm::MenuPart(part); }

bool RuntimeGun(UInt32 kind, chasm::LinkGun& gun) { return g_kind == RuntimeKind::Chasm && g_active && chasm::Gun(kind, gun); }

void RuntimeGunFire(UInt32 kind, const FireTold& fire) {
	if (g_kind == RuntimeKind::Chasm && g_active) {
		chasm::GunFire(kind, fire);
	}
}

void RuntimeHudPieces(UInt32 flags, const chasm::LinkHudPiece* pieces, UInt32 count) {
	if (g_kind == RuntimeKind::Chasm && g_active) {
		chasm::HudPieces(flags, pieces, count);
	}
}

void RuntimeGameDrawsBody(bool draws) {
	if (g_kind == RuntimeKind::Chasm) {
		chasm::NoteGameDrawsBody(draws);
	}
}

void RuntimeGameStance(bool crouched, float eyeAboveFeet) {
	if (g_kind == RuntimeKind::Chasm) {
		chasm::NoteGameStance(crouched, eyeAboveFeet);
	}
}

float RuntimeHeightComp() { return g_kind == RuntimeKind::Chasm && g_active ? chasm::HeightComp() : 0.0f; }

float RuntimeDuckDepth() { return g_kind == RuntimeKind::Chasm && g_active ? chasm::DuckDepth() : 0.0f; }

bool RuntimeBody(chasm::LinkBody& body) { return g_kind == RuntimeKind::Chasm && g_active && chasm::Body(body); }

void RuntimeGunsCarried(UInt32 guns) {
	if (g_kind == RuntimeKind::Chasm) {
		chasm::NoteGunsCarried(guns);
	}
}

void RuntimeGunAmmo(UInt32 kind, const AmmoCounts& counts) {
	if (g_kind == RuntimeKind::Chasm && g_active) {
		chasm::GunAmmo(kind, counts);
	}
}

bool RuntimeAsksRecenter() { return g_kind == RuntimeKind::Chasm && chasm::TakeRecenter(); }

bool LastFrameTiming(openvr::CompositorFrameTiming& timing) {
	timing = openvr::CompositorFrameTiming{};
	timing.size = sizeof(timing);
	return g_compositor != nullptr && g_compositor->GetFrameTiming != nullptr && g_compositor->GetFrameTiming(&timing, 0);
}

bool QuitRequested() {
	if (g_system == nullptr) {
		return false;  // the framework's runtime ends with the game, not the game with it
	}
	bool quit = false;
	openvr::VREvent event;
	while (g_system->PollNextEvent(&event, sizeof(event))) {
		if (event.eventType == openvr::kEventQuit) {
			quit = true;
			g_system->AcknowledgeQuit_Exiting();
		}
	}
	return quit;
}

}  // namespace blvr::vr
