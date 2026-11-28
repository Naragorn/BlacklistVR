// openvr_mock.dll: a stand-in for openvr_api.dll with no SteamVR and no
// headset behind it, for the harness. BlacklistVR loads it when [Debug]
// OpenVRLibrary names it (tools/blvr-run.py --vr).
//
// Only the glue is here: the exports openvr_api.dll has, and the two function
// tables in the layout the plugin declares them (vr/OpenVRTypes.h - the same
// header, so the two cannot drift apart). What each call answers is decided
// in MockRuntime.h. An entry the plugin declares as a plain pointer stays
// null: the plugin does not call it.
//
// From the game's environment, read at VR_InitInternal:
//   BLVR_MOCK_HEADSET  "beyond" (default) or "dreamair"
//   BLVR_MOCK_HZ       the display rate over the headset's own
//   BLVR_MOCK_IPD      the eyes' distance in millimetres
// Beside the DLL: openvr_mock_poses.txt, the head over time (MockRuntime.h,
// "pose script"), its clock starting at VR_InitInternal.
//
// It writes openvr_mock.log beside itself: the headset it stands in for, the
// script, every texture size it is given, and each second how many pictures
// arrived for each eye - the harness's evidence of what the game submitted.
//
// The one thing done here and not in MockRuntime.h is waiting: WaitGetPoses
// holds the game to the headset's rate as the compositor does.
//
// Never part of a release.

#include "MockRuntime.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d11.h>

namespace {

using namespace blvr;
using namespace blvr::mockvr;

struct State {
	Headset headset = MakeHeadset(nullptr);
	PoseScript script;
	UInt64 origin = 0;
	UInt64 frequency = 1;
	HANDLE log = INVALID_HANDLE_VALUE;
	HMODULE module = nullptr;

	UInt32 submits[2] = {0, 0};
	UInt32 withPose[2] = {0, 0};
	UInt32 waits = 0;
	UInt64 lastReport = 0;
	UInt32 lastWidth[2] = {0, 0};
	UInt32 lastHeight[2] = {0, 0};
	openvr::VRTextureBounds lastBounds[2] = {};
};
State g;

UInt64 Now() {
	LARGE_INTEGER value;
	QueryPerformanceCounter(&value);
	return static_cast<UInt64>(value.QuadPart);
}

float SecondsSinceStart() { return static_cast<float>(static_cast<double>(Now() - g.origin) / static_cast<double>(g.frequency)); }

void Log(const char* format, ...) {
	if (g.log == INVALID_HANDLE_VALUE) {
		return;
	}
	char line[512];
	int prefix = _snprintf_s(line, 32, _TRUNCATE, "[%9.3f] ", g.origin != 0 ? SecondsSinceStart() : 0.0f);
	va_list args;
	va_start(args, format);
	int length = _vsnprintf_s(line + prefix, sizeof(line) - 3 - prefix, _TRUNCATE, format, args);
	va_end(args);
	if (length < 0) {
		length = static_cast<int>(sizeof(line)) - 4 - prefix;
	}
	length += prefix;
	line[length] = '\r';
	line[length + 1] = '\n';
	DWORD written = 0;
	WriteFile(g.log, line, static_cast<DWORD>(length) + 2, &written, nullptr);
}

// A file beside this DLL.
bool BesideMe(const char* name, char* out, UInt32 capacity) {
	char path[MAX_PATH];
	const DWORD length = GetModuleFileNameA(g.module, path, sizeof(path));
	if (length == 0 || length >= sizeof(path)) {
		return false;
	}
	char* slash = nullptr;
	for (char* p = path; *p != '\0'; ++p) {
		if (*p == '\\' || *p == '/') {
			slash = p;
		}
	}
	if (slash == nullptr) {
		return false;
	}
	slash[1] = '\0';
	return _snprintf_s(out, capacity, _TRUNCATE, "%s%s", path, name) > 0;
}

void LoadScript() {
	char path[MAX_PATH];
	if (!BesideMe("openvr_mock_poses.txt", path, sizeof(path))) {
		return;
	}
	const HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		Log("no pose script (%s) - the head rests", path);
		return;
	}
	static char text[16384];
	DWORD read = 0;
	ReadFile(file, text, sizeof(text) - 1, &read, nullptr);
	CloseHandle(file);
	text[read] = '\0';
	g.script = ParsePoseScript(text);
	Log("pose script: %u key(s), %u bad line(s)", g.script.count, g.script.badLines);
}

const char* Env(const char* name, char* buffer, UInt32 capacity) {
	const DWORD length = GetEnvironmentVariableA(name, buffer, capacity);
	return length != 0 && length < capacity ? buffer : nullptr;
}

// ----------------------------------------------------------------- system

void __stdcall GetRecommendedRenderTargetSize(UInt32* width, UInt32* height) {
	if (width != nullptr) {
		*width = g.headset.eyeWidth;
	}
	if (height != nullptr) {
		*height = g.headset.eyeHeight;
	}
}

void __stdcall GetProjectionRaw(int eye, float* left, float* right, float* top, float* bottom) {
	if (!KnownEye(eye) || left == nullptr || right == nullptr || top == nullptr || bottom == nullptr) {
		return;
	}
	*left = g.headset.raw[eye][0];
	*right = g.headset.raw[eye][1];
	*top = g.headset.raw[eye][2];
	*bottom = g.headset.raw[eye][3];
}

openvr::HmdMatrix34 __stdcall GetEyeToHeadTransform(int eye) { return EyeToHead(g.headset, eye); }

void __stdcall GetDeviceToAbsoluteTrackingPose(int, float, openvr::TrackedDevicePose* poses, UInt32 count) {
	FillPoses(poses, count, PoseKeyAt(g.script, SecondsSinceStart()));
}

UInt32 __stdcall GetTrackedDeviceIndexForControllerRole(int) { return openvr::kTrackedDeviceIndexInvalid; }
int __stdcall GetControllerRoleForTrackedDeviceIndex(UInt32) { return 0; }
int __stdcall GetTrackedDeviceClass(UInt32 device) {
	return device == openvr::kTrackedDeviceIndexHmd ? kDeviceClassHmd : kDeviceClassInvalid;
}
bool __stdcall IsTrackedDeviceConnected(UInt32 device) { return device == openvr::kTrackedDeviceIndexHmd; }

float __stdcall GetFloatTrackedDeviceProperty(UInt32 device, int property, int* error) {
	const bool known = device == openvr::kTrackedDeviceIndexHmd &&
	                   (property == openvr::kPropDisplayFrequency || property == openvr::kPropSecondsFromVsyncToPhotons);
	if (error != nullptr) {
		*error = known ? kPropErrorSuccess
		               : (device == openvr::kTrackedDeviceIndexHmd ? kPropErrorUnknownProperty : kPropErrorInvalidDevice);
	}
	if (!known) {
		return 0.0f;
	}
	return property == openvr::kPropDisplayFrequency ? g.headset.displayHz : 0.011f;
}

UInt32 __stdcall GetStringTrackedDeviceProperty(UInt32 device, int property, char* value, UInt32 size, int* error) {
	const char* text = nullptr;
	if (device == openvr::kTrackedDeviceIndexHmd) {
		text = property == openvr::kPropModelNumber ? g.headset.model
		     : property == openvr::kPropManufacturerName ? "BlacklistVR" : nullptr;
	}
	if (error != nullptr) {
		*error = text != nullptr ? kPropErrorSuccess : kPropErrorUnknownProperty;
	}
	if (text == nullptr) {
		return 0;
	}
	const UInt32 needed = static_cast<UInt32>(std::strlen(text)) + 1;
	if (value != nullptr && size >= needed) {
		std::memcpy(value, text, needed);
	}
	return needed;
}

bool __stdcall PollNextEvent(openvr::VREvent*, UInt32) { return false; }
bool __stdcall GetControllerState(UInt32, openvr::VRControllerState*, UInt32) { return false; }
bool __stdcall GetControllerStateWithPose(int, UInt32, openvr::VRControllerState*, UInt32, openvr::TrackedDevicePose*) {
	return false;
}
void __stdcall AcknowledgeQuit_Exiting() {}

// ------------------------------------------------------------- compositor

void __stdcall SetTrackingSpace(int origin) { Log("SetTrackingSpace(%d)", origin); }

void ReportIfDue() {
	const UInt64 now = Now();
	if (now - g.lastReport < g.frequency) {
		return;
	}
	Log("last second: %u wait(s), left %u picture(s) (%u with a pose), right %u (%u with a pose)", g.waits,
	    g.submits[0], g.withPose[0], g.submits[1], g.withPose[1]);
	g.lastReport = now;
	g.waits = 0;
	g.submits[0] = g.submits[1] = g.withPose[0] = g.withPose[1] = 0;
}

int __stdcall WaitGetPoses(openvr::TrackedDevicePose* renderPoses, UInt32 renderCount,
                           openvr::TrackedDevicePose* gamePoses, UInt32 gameCount) {
	// Sleeps until shortly before the beat, then spins the rest: Sleep alone
	// is too coarse to hold a display's rate.
	const UInt64 beat = NextBeat(Now(), g.origin, g.frequency, g.headset.displayHz);
	for (;;) {
		const UInt64 now = Now();
		if (now >= beat) {
			break;
		}
		const UInt64 leftMs = (beat - now) * 1000 / g.frequency;
		if (leftMs > 2) {
			Sleep(static_cast<DWORD>(leftMs - 1));
		} else {
			YieldProcessor();
		}
	}
	const PoseKey head = PoseKeyAt(g.script, SecondsSinceStart());
	FillPoses(renderPoses, renderCount, head);
	FillPoses(gamePoses, gameCount, head);
	++g.waits;
	ReportIfDue();
	return openvr::kCompositorErrorNone;
}

int __stdcall Submit(int eye, const openvr::Texture* texture, const openvr::VRTextureBounds* bounds, int flags) {
	if (!KnownEye(eye) || texture == nullptr || texture->handle == nullptr) {
		Log("Submit refused: eye %d, texture %p", eye, texture != nullptr ? texture->handle : nullptr);
		return kCompositorErrorRequestFailed;
	}
	if (texture->type != openvr::kTextureTypeDirectX) {
		Log("Submit refused: texture type %d is not Direct3D 11", texture->type);
		return openvr::kCompositorErrorTextureUsesUnsupportedFormat;
	}
	D3D11_TEXTURE2D_DESC description;
	static_cast<ID3D11Texture2D*>(texture->handle)->GetDesc(&description);
	if (description.Width != g.lastWidth[eye] || description.Height != g.lastHeight[eye]) {
		g.lastWidth[eye] = description.Width;
		g.lastHeight[eye] = description.Height;
		Log("%s eye: a %ux%u texture, format %u, colour space %d, flags %X", eye == 0 ? "left" : "right",
		    description.Width, description.Height, static_cast<UInt32>(description.Format), texture->colorSpace,
		    flags);
	}
	const openvr::VRTextureBounds part = bounds != nullptr ? *bounds : openvr::VRTextureBounds{0.0f, 0.0f, 1.0f, 1.0f};
	if (std::memcmp(&part, &g.lastBounds[eye], sizeof(part)) != 0) {
		g.lastBounds[eye] = part;
		Log("%s eye: bounds u %.4f..%.4f, v %.4f..%.4f%s - %.0fx%.0f of the texture's pixels", eye == 0 ? "left" : "right",
		    part.uMin, part.uMax, part.vMin, part.vMax, bounds != nullptr ? "" : " (none given)",
		    (part.uMax - part.uMin) * description.Width, (part.vMax - part.vMin) * description.Height);
	}
	++g.submits[eye];
	if ((flags & openvr::kSubmitTextureWithPose) != 0) {
		++g.withPose[eye];
	}
	return openvr::kCompositorErrorNone;
}

void __stdcall ClearLastSubmittedFrame() {}
bool __stdcall GetFrameTiming(openvr::CompositorFrameTiming*, UInt32) { return false; }
void __stdcall FadeToColor(float, float, float, float, float, bool) {}
void __stdcall FadeGrid(float, bool) {}
float __stdcall GetCurrentGridAlpha() { return 0.0f; }
void __stdcall ShowMirrorWindow() {}
void __stdcall CompositorDumpImages() {}
int __stdcall SetStageOverride_Async(const char*, const openvr::HmdMatrix34*, const openvr::StageRenderSettings*, UInt32) {
	return openvr::kCompositorErrorNone;
}
void __stdcall ClearStageOverride() {}

// ---------------------------------------------------------------- overlay
// The plugin's overlays: its screen in the room, the interface's layer, its
// own reticle. The log says what each was told, by its key: every show and
// hide, every new place, size and part of its texture, and how many textures
// it was given between.

struct OverlayState {
	bool made = false;
	char key[48] = "";
	bool shown = false;
	UInt32 textures = 0;       // textures given since the last line about them
	UInt32 texturesInAll = 0;
	openvr::HmdMatrix34 place{};
	int placed = 0;            // 0 not yet, 1 in a tracking space, 2 against a device
	float width = 0.0f;
	openvr::VRTextureBounds bounds{};
};
constexpr UInt32 kOverlays = 4;
OverlayState g_overlays[kOverlays];
constexpr openvr::VROverlayHandle kFirstOverlay = 0x4242;
constexpr int kOverlayErrorUnknownOverlay = 10;  // VROverlayError_UnknownOverlay
constexpr int kOverlayErrorNoRoom = 999;         // the stand-in's own: more overlays than it keeps

OverlayState* OverlayOf(openvr::VROverlayHandle handle) {
	const UInt64 index = handle - kFirstOverlay;
	return handle >= kFirstOverlay && index < kOverlays && g_overlays[index].made ? &g_overlays[index] : nullptr;
}

int __stdcall CreateOverlay(const char* key, const char* name, openvr::VROverlayHandle* handle) {
	for (UInt32 i = 0; i < kOverlays; ++i) {
		if (g_overlays[i].made) {
			continue;
		}
		g_overlays[i] = OverlayState{};
		g_overlays[i].made = true;
		strncpy_s(g_overlays[i].key, key != nullptr ? key : "(null)", _TRUNCATE);
		if (handle != nullptr) {
			*handle = kFirstOverlay + i;
		}
		Log("CreateOverlay(%s, %s)", g_overlays[i].key, name != nullptr ? name : "(null)");
		return openvr::kOverlayErrorNone;
	}
	Log("CreateOverlay(%s) refused: the stand-in keeps %u overlays", key != nullptr ? key : "(null)", kOverlays);
	return kOverlayErrorNoRoom;
}

int __stdcall DestroyOverlay(openvr::VROverlayHandle handle) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	overlay->made = false;
	return openvr::kOverlayErrorNone;
}

int __stdcall SetOverlayFlag(openvr::VROverlayHandle handle, int flag, bool enabled) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	Log("SetOverlayFlag(%s, %08X, %d)", overlay->key, static_cast<UInt32>(flag), enabled ? 1 : 0);
	return openvr::kOverlayErrorNone;
}

int __stdcall SetOverlaySortOrder(openvr::VROverlayHandle handle, UInt32) {
	return OverlayOf(handle) != nullptr ? openvr::kOverlayErrorNone : kOverlayErrorUnknownOverlay;
}

int __stdcall SetOverlayWidthInMeters(openvr::VROverlayHandle handle, float metres) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	if (metres != overlay->width) {
		overlay->width = metres;
		Log("the overlay %s is %.3f m wide", overlay->key, metres);
	}
	return openvr::kOverlayErrorNone;
}

int __stdcall SetOverlayTextureBounds(openvr::VROverlayHandle handle, const openvr::VRTextureBounds* bounds) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	if (bounds != nullptr && std::memcmp(bounds, &overlay->bounds, sizeof(*bounds)) != 0) {
		overlay->bounds = *bounds;
		Log("the overlay %s shows u %.4f..%.4f, v %.4f..%.4f of its texture", overlay->key, bounds->uMin, bounds->uMax,
		    bounds->vMin, bounds->vMax);
	}
	return openvr::kOverlayErrorNone;
}

int __stdcall SetOverlayTransformAbsolute(openvr::VROverlayHandle handle, int origin, const openvr::HmdMatrix34* place) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	if (place != nullptr && (overlay->placed != 1 || std::memcmp(place, &overlay->place, sizeof(*place)) != 0)) {
		overlay->place = *place;
		overlay->placed = 1;
		Log("the overlay %s stands at (%.3f %.3f %.3f) m of space %d, its right (%.3f %.3f %.3f), its up (%.3f %.3f %.3f)",
		    overlay->key, place->m[0][3], place->m[1][3], place->m[2][3], origin, place->m[0][0], place->m[1][0],
		    place->m[2][0], place->m[0][1], place->m[1][1], place->m[2][1]);
	}
	return openvr::kOverlayErrorNone;
}

int __stdcall SetOverlayTransformTrackedDeviceRelative(openvr::VROverlayHandle handle, UInt32 device,
                                                       const openvr::HmdMatrix34* place) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	if (place != nullptr && (overlay->placed != 2 || std::memcmp(place, &overlay->place, sizeof(*place)) != 0)) {
		overlay->place = *place;
		overlay->placed = 2;
		Log("the overlay %s is fixed to device %u, at (%.3f %.3f %.3f) m from it", overlay->key, device, place->m[0][3],
		    place->m[1][3], place->m[2][3]);
	}
	return openvr::kOverlayErrorNone;
}

void SayOverlayTextures(OverlayState& overlay) {
	if (overlay.textures != 0) {
		Log("the overlay %s was given %u texture(s), %u in all", overlay.key, overlay.textures, overlay.texturesInAll);
		overlay.textures = 0;
	}
}

int __stdcall ShowOverlay(openvr::VROverlayHandle handle) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	if (!overlay->shown) {
		overlay->shown = true;
		Log("ShowOverlay: the overlay %s is shown", overlay->key);
	}
	return openvr::kOverlayErrorNone;
}

int __stdcall HideOverlay(openvr::VROverlayHandle handle) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	if (overlay->shown) {
		overlay->shown = false;
		SayOverlayTextures(*overlay);
		Log("HideOverlay: the overlay %s is hidden", overlay->key);
	}
	return openvr::kOverlayErrorNone;
}

int __stdcall SetOverlayTexture(openvr::VROverlayHandle handle, const openvr::Texture* texture) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	if (texture == nullptr || texture->handle == nullptr) {
		Log("SetOverlayTexture(%s) refused: no texture", overlay->key);
		return 24;  // VROverlayError_InvalidTexture
	}
	if (overlay->texturesInAll == 0) {
		Log("SetOverlayTexture(%s): the first texture - type %d, colour space %d", overlay->key, texture->type,
		    texture->colorSpace);
	}
	++overlay->textures;
	++overlay->texturesInAll;
	if (overlay->textures >= 450) {
		SayOverlayTextures(*overlay);
	}
	return openvr::kOverlayErrorNone;
}

int __stdcall SetOverlayRaw(openvr::VROverlayHandle handle, void* buffer, UInt32 width, UInt32 height, UInt32 bytesPerPixel) {
	OverlayState* overlay = OverlayOf(handle);
	if (overlay == nullptr) {
		return kOverlayErrorUnknownOverlay;
	}
	if (buffer == nullptr || width == 0 || height == 0) {
		Log("SetOverlayRaw(%s) refused: no picture", overlay->key);
		return 24;  // VROverlayError_InvalidTexture
	}
	Log("SetOverlayRaw(%s): a picture from memory, %ux%u, %u bytes a pixel", overlay->key, width, height, bytesPerPixel);
	return openvr::kOverlayErrorNone;
}

openvr::IVRSystemFnTable g_system;
openvr::IVRCompositorFnTable g_compositor;
openvr::IVROverlayFnTable g_overlay;

void FillTables() {
	g_system = openvr::IVRSystemFnTable{};
	g_system.GetRecommendedRenderTargetSize = &GetRecommendedRenderTargetSize;
	g_system.GetProjectionRaw = &GetProjectionRaw;
	g_system.GetEyeToHeadTransform = &GetEyeToHeadTransform;
	g_system.GetDeviceToAbsoluteTrackingPose = &GetDeviceToAbsoluteTrackingPose;
	g_system.GetTrackedDeviceIndexForControllerRole = &GetTrackedDeviceIndexForControllerRole;
	g_system.GetControllerRoleForTrackedDeviceIndex = &GetControllerRoleForTrackedDeviceIndex;
	g_system.GetTrackedDeviceClass = &GetTrackedDeviceClass;
	g_system.IsTrackedDeviceConnected = &IsTrackedDeviceConnected;
	g_system.GetFloatTrackedDeviceProperty = &GetFloatTrackedDeviceProperty;
	g_system.GetStringTrackedDeviceProperty = &GetStringTrackedDeviceProperty;
	g_system.PollNextEvent = &PollNextEvent;
	g_system.GetControllerState = &GetControllerState;
	g_system.GetControllerStateWithPose = &GetControllerStateWithPose;
	g_system.AcknowledgeQuit_Exiting = &AcknowledgeQuit_Exiting;

	g_compositor = openvr::IVRCompositorFnTable{};
	g_compositor.SetTrackingSpace = &SetTrackingSpace;
	g_compositor.WaitGetPoses = &WaitGetPoses;
	g_compositor.Submit = &Submit;
	g_compositor.ClearLastSubmittedFrame = &ClearLastSubmittedFrame;
	g_compositor.GetFrameTiming = &GetFrameTiming;
	g_compositor.FadeToColor = &FadeToColor;
	g_compositor.FadeGrid = &FadeGrid;
	g_compositor.GetCurrentGridAlpha = &GetCurrentGridAlpha;
	g_compositor.ShowMirrorWindow = &ShowMirrorWindow;
	g_compositor.CompositorDumpImages = &CompositorDumpImages;
	g_compositor.SetStageOverride_Async = &SetStageOverride_Async;
	g_compositor.ClearStageOverride = &ClearStageOverride;

	g_overlay = openvr::IVROverlayFnTable{};
	g_overlay.CreateOverlay = &CreateOverlay;
	g_overlay.DestroyOverlay = &DestroyOverlay;
	g_overlay.SetOverlayFlag = &SetOverlayFlag;
	g_overlay.SetOverlaySortOrder = &SetOverlaySortOrder;
	g_overlay.SetOverlayWidthInMeters = &SetOverlayWidthInMeters;
	g_overlay.SetOverlayTextureBounds = &SetOverlayTextureBounds;
	g_overlay.SetOverlayTransformAbsolute = &SetOverlayTransformAbsolute;
	g_overlay.ShowOverlay = &ShowOverlay;
	g_overlay.HideOverlay = &HideOverlay;
	g_overlay.SetOverlayTexture = &SetOverlayTexture;
	g_overlay.SetOverlayRaw = &SetOverlayRaw;
	g_overlay.SetOverlayTransformTrackedDeviceRelative = &SetOverlayTransformTrackedDeviceRelative;
}

}  // namespace

// -------------------------------------------------------------- exports
// VR_CALLTYPE is __cdecl, so the exported names carry no decoration.

extern "C" __declspec(dllexport) UInt32 __cdecl VR_InitInternal(int* error, int applicationType) {
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g.frequency = static_cast<UInt64>(frequency.QuadPart);
	char path[MAX_PATH];
	if (g.log == INVALID_HANDLE_VALUE && BesideMe("openvr_mock.log", path, sizeof(path))) {
		g.log = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	}
	g.origin = Now();
	g.lastReport = g.origin;

	char name[32], hz[32], ipd[32];
	g.headset = ConfiguredHeadset(Env("BLVR_MOCK_HEADSET", name, sizeof(name)), Env("BLVR_MOCK_HZ", hz, sizeof(hz)),
	                              Env("BLVR_MOCK_IPD", ipd, sizeof(ipd)));
	Log("VR_InitInternal(type %d): %s, %ux%u an eye, %.1f Hz, eyes %.1f mm apart", applicationType, g.headset.model,
	    g.headset.eyeWidth, g.headset.eyeHeight, g.headset.displayHz, (g.headset.eyeX[1] - g.headset.eyeX[0]) * 1000.0f);
	LoadScript();
	FillTables();
	if (error != nullptr) {
		*error = openvr::kInitErrorNone;
	}
	return 1;
}

extern "C" __declspec(dllexport) void __cdecl VR_ShutdownInternal() { Log("VR_ShutdownInternal"); }

extern "C" __declspec(dllexport) void* __cdecl VR_GetGenericInterface(const char* version, int* error) {
	void* table = nullptr;
	switch (InterfaceByName(version)) {
	case Interface::System: table = &g_system; break;
	case Interface::Compositor: table = &g_compositor; break;
	case Interface::Overlay: table = &g_overlay; break;
	case Interface::None: break;
	}
	if (error != nullptr) {
		*error = table != nullptr ? openvr::kInitErrorNone : kInitErrorInterfaceNotFound;
	}
	if (table == nullptr) {
		Log("VR_GetGenericInterface(%s): not there", version != nullptr ? version : "(null)");
	}
	return table;
}

extern "C" __declspec(dllexport) bool __cdecl VR_IsHmdPresent() { return true; }
extern "C" __declspec(dllexport) bool __cdecl VR_IsRuntimeInstalled() { return true; }
extern "C" __declspec(dllexport) const char* __cdecl VR_GetVRInitErrorAsEnglishDescription(int) {
	return "the stand-in runtime has no errors of its own";
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
	if (reason == DLL_PROCESS_ATTACH) {
		g.module = module;
		DisableThreadLibraryCalls(module);
	}
	return TRUE;
}
