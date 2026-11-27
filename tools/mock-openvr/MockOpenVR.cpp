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

openvr::IVRSystemFnTable g_system;
openvr::IVRCompositorFnTable g_compositor;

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
