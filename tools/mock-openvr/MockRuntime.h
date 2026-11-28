#pragma once

// What BlacklistVR's stand-in OpenVR runtime answers (MockOpenVR.cpp,
// openvr_mock.dll), apart from the function tables and the clock, so that
// every decision runs in a unit test (tests/MockRuntimeTest.cpp).
//
// The stand-in is for the harness alone: BlacklistVR loads it in place of
// openvr_api.dll when [Debug] OpenVRLibrary names it, and then runs VR with
// no SteamVR and no headset behind it. It stands in for one of two headsets
// with the numbers their owner's logs hold (OBVR's stand-in,
// tools/mock-openvr/MockRuntime.h there, has the measurements' sources): the
// eye size SteamVR recommends, the display rate, both eyes' raw projection
// and the eyes' distance. The head it reports follows a pose script.

#include <cstdlib>
#include <cstring>

#include "core/Types.h"
#include "vr/OpenVRTypes.h"
#include "vr/VrMath.h"

namespace blvr::mockvr {

namespace openvr = blvr::vr::openvr;

constexpr int kInitErrorInterfaceNotFound = 105;  // VRInitError_Init_InterfaceNotFound
constexpr int kTrackingRunningOk = 200;           // TrackingResult_Running_OK
constexpr int kTrackingUninitialized = 1;         // TrackingResult_Uninitialized
constexpr int kDeviceClassInvalid = 0;            // TrackedDeviceClass_Invalid
constexpr int kDeviceClassHmd = 1;                // TrackedDeviceClass_HMD
constexpr int kPropErrorSuccess = 0;              // TrackedProp_Success
constexpr int kPropErrorUnknownProperty = 4;      // TrackedProp_UnknownProperty
constexpr int kPropErrorInvalidDevice = 5;        // TrackedProp_InvalidDevice
constexpr int kCompositorErrorRequestFailed = 1;  // VRCompositorError_RequestFailed

// -------------------------------------------------------------- interfaces

enum class Interface { None, System, Compositor, Overlay };

inline Interface InterfaceByName(const char* name) {
	if (name == nullptr) {
		return Interface::None;
	}
	if (std::strcmp(name, openvr::kIVRSystemFnTableVersion) == 0) {
		return Interface::System;
	}
	if (std::strcmp(name, openvr::kIVRCompositorFnTableVersion) == 0) {
		return Interface::Compositor;
	}
	if (std::strcmp(name, openvr::kIVROverlayFnTableVersion) == 0) {
		return Interface::Overlay;
	}
	return Interface::None;
}

// ----------------------------------------------------------------- headset

struct Headset {
	const char* model = "";
	UInt32 eyeWidth = 0;
	UInt32 eyeHeight = 0;
	float displayHz = 0.0f;
	// GetProjectionRaw per eye: left, right, top, bottom.
	float raw[2][4] = {};
	// Each eye's place right of the head's middle, metres.
	float eyeX[2] = {};
};

inline char LowerAscii(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

inline bool SameNoCase(const char* a, const char* b) {
	for (; *a != 0 && *b != 0; ++a, ++b) {
		if (LowerAscii(*a) != LowerAscii(*b)) {
			return false;
		}
	}
	return *a == *b;
}

// "beyond" (the default: the headset of the Linux machine the harness runs
// on) or "dreamair". An unknown name is the default.
inline Headset MakeHeadset(const char* name) {
	Headset headset;
	if (name != nullptr && SameNoCase(name, "dreamair")) {
		const float left[4] = {-1.4019f, 1.2131f, -1.0913f, 1.0913f};
		const float right[4] = {-1.2131f, 1.4019f, -1.0913f, 1.0913f};
		headset.model = "BlacklistVR stand-in (Pimax Dream Air)";
		headset.eyeWidth = 4036;
		headset.eyeHeight = 3376;
		headset.displayHz = 72.0f;
		std::memcpy(headset.raw[0], left, sizeof(left));
		std::memcpy(headset.raw[1], right, sizeof(right));
		headset.eyeX[0] = -0.0315f;
		headset.eyeX[1] = 0.0315f;
		return headset;
	}
	const float left[4] = {-1.1516f, 0.8250f, -1.1646f, 0.8165f};
	const float right[4] = {-0.8419f, 1.1417f, -1.1572f, 0.8309f};
	headset.model = "BlacklistVR stand-in (Bigscreen Beyond)";
	headset.eyeWidth = 2568;
	headset.eyeHeight = 2568;
	headset.displayHz = 75.0f;
	std::memcpy(headset.raw[0], left, sizeof(left));
	std::memcpy(headset.raw[1], right, sizeof(right));
	headset.eyeX[0] = -0.031f;
	headset.eyeX[1] = 0.031f;
	return headset;
}

// A whole text as one number inside [low, high]; false for anything else.
inline bool ParseNumber(const char* text, double low, double high, double& value) {
	if (text == nullptr || text[0] == 0) {
		return false;
	}
	char* end = nullptr;
	const double read = std::strtod(text, &end);
	if (end == text || *end != 0 || !(read >= low && read <= high)) {
		return false;
	}
	value = read;
	return true;
}

// The headset a run asked for: its name, and its rate (30 to 240 Hz) and the
// eyes' distance (50 to 80 mm) over the headset's own when they can be read.
inline Headset ConfiguredHeadset(const char* name, const char* hz, const char* ipdMm) {
	Headset headset = MakeHeadset(name);
	double value = 0.0;
	if (ParseNumber(hz, 30.0, 240.0, value)) {
		headset.displayHz = static_cast<float>(value);
	}
	if (ParseNumber(ipdMm, 50.0, 80.0, value)) {
		headset.eyeX[0] = static_cast<float>(-value / 2000.0);
		headset.eyeX[1] = static_cast<float>(value / 2000.0);
	}
	return headset;
}

inline bool KnownEye(int eye) { return eye == openvr::kEyeLeft || eye == openvr::kEyeRight; }

inline openvr::HmdMatrix34 EyeToHead(const Headset& headset, int eye) {
	vr::Pose pose;
	if (KnownEye(eye)) {
		pose.position.x = headset.eyeX[eye];
	}
	return vr::ToMatrix(pose);
}

// ------------------------------------------------------------- pose script

// The head over time: lines of
//   <seconds> <yaw> <pitch> <roll> <x> <y> <z>
// angles in degrees (yaw positive to the left, pitch positive up, roll
// positive tilting left - OpenVR's senses), the place in metres. Between two
// lines the head moves evenly; before the first and after the last it rests
// there. '#' starts a comment. No script: the head rests at kRestingHeight.
constexpr UInt32 kMaxPoseKeys = 64;
constexpr float kRestingHeight = 1.2f;  // a seated head

struct PoseKey {
	float seconds = 0.0f;
	float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
	float x = 0.0f, y = kRestingHeight, z = 0.0f;
};

struct PoseScript {
	PoseKey keys[kMaxPoseKeys];
	UInt32 count = 0;
	UInt32 badLines = 0;
};

// Reads one line into a key. False for a blank line, a comment, or a line
// that is not seven numbers; *malformed says which of those it was.
inline bool ParsePoseLine(const char* line, PoseKey& key, bool* malformed) {
	*malformed = false;
	while (*line == ' ' || *line == '\t') ++line;
	if (*line == 0 || *line == '#' || *line == '\r' || *line == '\n') {
		return false;
	}
	float* fields[7] = {&key.seconds, &key.yaw, &key.pitch, &key.roll, &key.x, &key.y, &key.z};
	const char* at = line;
	for (float* field : fields) {
		char* end = nullptr;
		const double value = std::strtod(at, &end);
		if (end == at) {
			*malformed = true;
			return false;
		}
		*field = static_cast<float>(value);
		at = end;
	}
	while (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n') ++at;
	if (*at != 0 && *at != '#') {
		*malformed = true;
		return false;
	}
	return true;
}

// Parses a whole script. Keys must come in rising time; one that does not is
// counted as a bad line and left out, as is one past the table's end.
inline PoseScript ParsePoseScript(const char* text) {
	PoseScript script;
	if (text == nullptr) {
		return script;
	}
	char line[256];
	const char* at = text;
	while (*at != 0) {
		UInt32 length = 0;
		while (*at != 0 && *at != '\n') {
			if (length + 1 < sizeof(line)) {
				line[length++] = *at;
			}
			++at;
		}
		if (*at == '\n') ++at;
		line[length] = 0;
		PoseKey key;
		bool malformed = false;
		if (!ParsePoseLine(line, key, &malformed)) {
			script.badLines += malformed ? 1 : 0;
			continue;
		}
		if (script.count == kMaxPoseKeys || (script.count != 0 && key.seconds <= script.keys[script.count - 1].seconds)) {
			++script.badLines;
			continue;
		}
		script.keys[script.count++] = key;
	}
	return script;
}

inline float Mix(float a, float b, float t) { return a + (b - a) * t; }

inline PoseKey PoseKeyAt(const PoseScript& script, float seconds) {
	if (script.count == 0) {
		return PoseKey{};
	}
	if (seconds <= script.keys[0].seconds) {
		return script.keys[0];
	}
	for (UInt32 i = 1; i < script.count; ++i) {
		const PoseKey& next = script.keys[i];
		if (seconds < next.seconds) {
			const PoseKey& before = script.keys[i - 1];
			const float t = (seconds - before.seconds) / (next.seconds - before.seconds);
			PoseKey key;
			key.seconds = seconds;
			key.yaw = Mix(before.yaw, next.yaw, t);
			key.pitch = Mix(before.pitch, next.pitch, t);
			key.roll = Mix(before.roll, next.roll, t);
			key.x = Mix(before.x, next.x, t);
			key.y = Mix(before.y, next.y, t);
			key.z = Mix(before.z, next.z, t);
			return key;
		}
	}
	return script.keys[script.count - 1];
}

inline openvr::HmdMatrix34 HeadMatrix(const PoseKey& key) {
	constexpr float kRadians = 3.14159265358979323846f / 180.0f;
	return vr::ToMatrix(vr::HeadPose(key.yaw * kRadians, key.pitch * kRadians, key.roll * kRadians, {key.x, key.y, key.z}));
}

// The array as WaitGetPoses and GetDeviceToAbsoluteTrackingPose fill it: the
// headset first, tracked, nothing connected after it.
inline void FillPoses(openvr::TrackedDevicePose* poses, UInt32 count, const PoseKey& head) {
	if (poses == nullptr) {
		return;
	}
	for (UInt32 i = 0; i < count; ++i) {
		poses[i] = openvr::TrackedDevicePose{};
		if (i == openvr::kTrackedDeviceIndexHmd) {
			poses[i].deviceToAbsoluteTracking = HeadMatrix(head);
			poses[i].trackingResult = kTrackingRunningOk;
			poses[i].poseIsValid = true;
			poses[i].deviceIsConnected = true;
		} else {
			poses[i].trackingResult = kTrackingUninitialized;
		}
	}
}

// ------------------------------------------------------------------ pacing

// The next beat of the display at or after `now`, in ticks of a clock with
// `frequency` ticks a second, the beats counted from `origin`. A frame that
// arrives exactly on a beat waits for the one after it - the compositor
// never hands the same frame's poses out twice.
inline UInt64 NextBeat(UInt64 now, UInt64 origin, UInt64 frequency, float hz) {
	if (frequency == 0 || !(hz > 0.0f) || now < origin) {
		return now;
	}
	const double period = static_cast<double>(frequency) / hz;
	const UInt64 beats = static_cast<UInt64>(static_cast<double>(now - origin) / period) + 1;
	return origin + static_cast<UInt64>(static_cast<double>(beats) * period + 0.5);
}

}  // namespace blvr::mockvr
