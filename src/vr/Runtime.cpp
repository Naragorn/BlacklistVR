#include "vr/Runtime.h"

#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "platform/Paths.h"

namespace blvr::vr {
namespace {

HMODULE g_library = nullptr;
const openvr::IVRSystemFnTable* g_system = nullptr;
const openvr::IVRCompositorFnTable* g_compositor = nullptr;
const openvr::IVROverlayFnTable* g_overlay = nullptr;
openvr::VROverlayHandle g_screen = openvr::kOverlayHandleInvalid;
bool g_screenShown = false;
// Pictures the runtime refused in a row. After a few the screen is given up
// for the session: what would go to it stays in the eyes' pictures, rather
// than the player sitting before nothing.
UInt32 g_screenRefusals = 0;
constexpr UInt32 kScreenRefusalsAllowed = 5;
HeadsetInfo g_headset;
bool g_active = false;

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

// The screen in the room: one overlay, made at the start. Without the
// overlay table, or where the runtime refuses, there is none, and what would
// go to it stays in the eyes' pictures.
void MakeScreen(openvr::VR_GetGenericInterfaceFn getInterface) {
	int error = 0;
	g_overlay = static_cast<const openvr::IVROverlayFnTable*>(getInterface(openvr::kIVROverlayFnTableVersion, &error));
	if (g_overlay == nullptr || g_overlay->CreateOverlay == nullptr) {
		g_overlay = nullptr;
		BLVR_LOG("OpenVR: the runtime has no %s (error %d) - no screen in the room", openvr::kIVROverlayFnTableVersion, error);
		return;
	}
	const int made = g_overlay->CreateOverlay("blacklistvr.screen", "BlacklistVR Screen", &g_screen);
	if (made != openvr::kOverlayErrorNone || g_screen == openvr::kOverlayHandleInvalid) {
		g_screen = openvr::kOverlayHandleInvalid;
		BLVR_LOG("OpenVR: the screen in the room is refused (overlay error %d)", made);
		return;
	}
	// The picture is a copy of the game's frame: its alpha is whatever the
	// game left there.
	const int flagged = g_overlay->SetOverlayFlag(g_screen, openvr::kOverlayFlagIgnoreTextureAlpha, true);
	BLVR_LOG("OpenVR: a screen in the room (an overlay; the flag for its alpha answers %d)", flagged);
}

}  // namespace

bool ScreenReady() {
	return g_overlay != nullptr && g_screen != openvr::kOverlayHandleInvalid && g_screenRefusals < kScreenRefusalsAllowed;
}

int ShowScreen(void* sharedHandle, const EyeBounds& part, const Pose& inRoom, float widthMetres) {
	if (!ScreenReady() || sharedHandle == nullptr) {
		return -1;
	}
	const openvr::HmdMatrix34 place = ToMatrix(inRoom);
	const openvr::VRTextureBounds bounds{part.uMin, part.vMin, part.uMax, part.vMax};
	openvr::Texture texture{};
	texture.handle = sharedHandle;
	texture.type = openvr::kTextureTypeDxgiSharedHandle;
	texture.colorSpace = openvr::kColorSpaceGamma;
	g_overlay->SetOverlayWidthInMeters(g_screen, widthMetres);
	g_overlay->SetOverlayTextureBounds(g_screen, &bounds);
	g_overlay->SetOverlayTransformAbsolute(g_screen, openvr::kTrackingUniverseSeated, &place);
	int error = g_overlay->SetOverlayTexture(g_screen, &texture);
	if (error == openvr::kOverlayErrorNone && !g_screenShown) {
		error = g_overlay->ShowOverlay(g_screen);
		g_screenShown = error == openvr::kOverlayErrorNone;
	}
	static int s_lastError = 0;
	if (error != s_lastError) {
		s_lastError = error;
		BLVR_LOG("OpenVR: the screen in the room answers %d", error);
	}
	g_screenRefusals = error == openvr::kOverlayErrorNone ? 0 : g_screenRefusals + 1;
	if (g_screenRefusals == kScreenRefusalsAllowed) {
		BLVR_LOG("OpenVR: the runtime refused the screen's picture %u times in a row - no screen in the room this session; "
		         "menus stay in the eyes' pictures",
		         kScreenRefusalsAllowed);
		g_overlay->HideOverlay(g_screen);
		g_screenShown = false;
	}
	return error;
}

void HideScreen() {
	if (ScreenReady() && g_screenShown) {
		g_overlay->HideOverlay(g_screen);
	}
	g_screenShown = false;
}

bool StartRuntime(const char* library) {
	if (g_active) {
		return true;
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
	MakeScreen(getInterface);
	g_active = true;
	return true;
}

bool RuntimeActive() { return g_active; }

const HeadsetInfo& Headset() { return g_headset; }

bool WaitPoses(openvr::HmdMatrix34& head) {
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
	openvr::TrackedDevicePose poses[1];
	g_system->GetDeviceToAbsoluteTrackingPose(openvr::kTrackingUniverseSeated, secondsFromNow, poses, 1);
	if (!poses[0].poseIsValid) {
		return false;
	}
	head = poses[0].deviceToAbsoluteTracking;
	return true;
}

int SubmitEye(int eye, void* texture, const EyeBounds& bounds, const openvr::HmdMatrix34* renderedWith) {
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

bool LastFrameTiming(openvr::CompositorFrameTiming& timing) {
	timing = openvr::CompositorFrameTiming{};
	timing.size = sizeof(timing);
	return g_compositor->GetFrameTiming != nullptr && g_compositor->GetFrameTiming(&timing, 0);
}

bool QuitRequested() {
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
