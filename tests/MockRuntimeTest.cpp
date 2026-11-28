// Checks what the stand-in OpenVR runtime answers (tools/mock-openvr/MockRuntime.h).

#include <cmath>
#include <cstdio>

#include "MockRuntime.h"

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

bool Near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) <= tolerance; }

using namespace blvr::mockvr;

void TestInterfaces() {
	std::printf("Interfaces\n");
	Check(InterfaceByName("FnTable:IVRSystem_026") == Interface::System, "the system table by its version");
	Check(InterfaceByName("FnTable:IVRCompositor_029") == Interface::Compositor, "the compositor table by its version");
	Check(InterfaceByName("FnTable:IVROverlay_028") == Interface::Overlay, "the overlay table by its version");
	Check(InterfaceByName("IVRSystem_026") == Interface::None, "the C++ flavour is not there");
	Check(InterfaceByName("FnTable:IVRSystem_027") == Interface::None, "another version is not there");
	Check(InterfaceByName(nullptr) == Interface::None, "no name");
}

void TestHeadsets() {
	std::printf("Headsets\n");
	const Headset beyond = MakeHeadset(nullptr);
	Check(beyond.eyeWidth == 2568 && beyond.eyeHeight == 2568 && Near(beyond.displayHz, 75.0f), "the Beyond by default");
	Check(Near(beyond.raw[0][0], -1.1516f) && Near(beyond.raw[1][1], 1.1417f), "its raw projections");
	Check(Near(beyond.eyeX[0], -0.031f) && Near(beyond.eyeX[1], 0.031f), "its eyes 62 mm apart");
	Check(MakeHeadset("BEYOND").eyeWidth == 2568 && MakeHeadset("unknown").eyeWidth == 2568, "by name without case; an unknown name is the default");

	const Headset air = MakeHeadset("DreamAir");
	Check(air.eyeWidth == 4036 && air.eyeHeight == 3376 && Near(air.displayHz, 72.0f), "the Dream Air by name");
	Check(Near(air.eyeX[1] - air.eyeX[0], 0.063f), "its eyes 63 mm apart");

	Headset set = ConfiguredHeadset("beyond", "90", "64");
	Check(Near(set.displayHz, 90.0f) && Near(set.eyeX[0], -0.032f) && Near(set.eyeX[1], 0.032f), "rate and eye distance over the headset's own");
	set = ConfiguredHeadset("beyond", "20", "100");
	Check(Near(set.displayHz, 75.0f) && Near(set.eyeX[1], 0.031f), "values out of range are left out");
	set = ConfiguredHeadset("beyond", "90hz", "");
	Check(Near(set.displayHz, 75.0f) && Near(set.eyeX[1], 0.031f), "values that are not numbers are left out");
	set = ConfiguredHeadset(nullptr, nullptr, nullptr);
	Check(set.eyeWidth == 2568, "nothing configured: the default");

	const blvr::vr::openvr::HmdMatrix34 right = EyeToHead(beyond, 1);
	Check(Near(right.m[0][3], 0.031f) && right.m[0][0] == 1.0f && right.m[1][1] == 1.0f && right.m[2][2] == 1.0f, "an eye is offset sideways, not turned");
	Check(EyeToHead(beyond, 2).m[0][3] == 0.0f, "an eye that is neither sits in the middle");
}

void TestPoseLines() {
	std::printf("Pose lines\n");
	PoseKey key;
	bool malformed = false;
	Check(ParsePoseLine("  1.5 10 -5 2.5 0.1 1.2 -0.3  # look", key, &malformed) && !malformed, "seven numbers and a comment");
	Check(Near(key.seconds, 1.5f) && Near(key.yaw, 10.0f) && Near(key.pitch, -5.0f) && Near(key.roll, 2.5f), "time and angles");
	Check(Near(key.x, 0.1f) && Near(key.y, 1.2f) && Near(key.z, -0.3f), "the place");
	Check(!ParsePoseLine("", key, &malformed) && !malformed, "a blank line is skipped quietly");
	Check(!ParsePoseLine("   # only a comment", key, &malformed) && !malformed, "a comment is skipped quietly");
	Check(!ParsePoseLine("1 2 3 4 5 6", key, &malformed) && malformed, "six numbers are malformed");
	Check(!ParsePoseLine("1 2 3 4 5 6 7 8", key, &malformed) && malformed, "eight numbers are malformed");
	Check(!ParsePoseLine("1 2 x 4 5 6 7", key, &malformed) && malformed, "a word is malformed");
	Check(ParsePoseLine("0 0 0 0 0 0 0\r", key, &malformed), "a carriage return at the end is taken");
}

void TestPoseScript() {
	std::printf("Pose script\n");
	const PoseScript script = ParsePoseScript("# head\n0 0 0 0 0 1.2 0\n2 90 0 0 0 1.2 0\n\n1 5 5 5 5 5 5\nbad line\n4 90 30 -10 0.5 1.0 -1\n");
	Check(script.count == 3, "three keys in rising time");
	Check(script.badLines == 2, "a key out of order and a malformed line are counted");

	PoseKey at = PoseKeyAt(script, -1.0f);
	Check(Near(at.yaw, 0.0f) && Near(at.y, 1.2f), "before the first key: the first");
	at = PoseKeyAt(script, 1.0f);
	Check(Near(at.yaw, 45.0f) && Near(at.pitch, 0.0f), "halfway between two keys");
	at = PoseKeyAt(script, 2.0f);
	Check(Near(at.yaw, 90.0f) && Near(at.pitch, 0.0f), "exactly on a key");
	at = PoseKeyAt(script, 3.0f);
	Check(Near(at.yaw, 90.0f) && Near(at.pitch, 15.0f) && Near(at.roll, -5.0f) && Near(at.x, 0.25f) && Near(at.y, 1.1f) && Near(at.z, -0.5f),
	      "every value moves evenly");
	at = PoseKeyAt(script, 99.0f);
	Check(Near(at.pitch, 30.0f) && Near(at.z, -1.0f), "after the last key: the last");

	const PoseScript none = ParsePoseScript(nullptr);
	at = PoseKeyAt(none, 5.0f);
	Check(none.count == 0 && Near(at.yaw, 0.0f) && Near(at.y, kRestingHeight), "no script: a resting head");
	Check(ParsePoseScript("").count == 0, "an empty script");

	char many[kMaxPoseKeys * 24 + 64];
	UInt32 used = 0;
	for (UInt32 i = 0; i < kMaxPoseKeys + 3; ++i) {
		used += static_cast<UInt32>(std::snprintf(many + used, sizeof(many) - used, "%u 0 0 0 0 0 0\n", i));
	}
	const PoseScript full = ParsePoseScript(many);
	Check(full.count == kMaxPoseKeys && full.badLines == 3, "keys past the table are counted as bad lines");
}

void TestPoses() {
	std::printf("Poses\n");
	PoseKey head;
	head.yaw = 90.0f;
	head.x = 1.0f;
	head.y = 1.5f;
	head.z = 2.0f;
	blvr::vr::openvr::TrackedDevicePose poses[3];
	FillPoses(poses, 3, head);
	Check(poses[0].poseIsValid && poses[0].deviceIsConnected && poses[0].trackingResult == kTrackingRunningOk, "the headset is tracked");
	// Turned 90 degrees left: the back axis (third column) is +x.
	Check(Near(poses[0].deviceToAbsoluteTracking.m[0][2], 1.0f) && Near(poses[0].deviceToAbsoluteTracking.m[2][2], 0.0f), "its matrix carries the turn");
	Check(Near(poses[0].deviceToAbsoluteTracking.m[0][3], 1.0f) && Near(poses[0].deviceToAbsoluteTracking.m[1][3], 1.5f) &&
	      Near(poses[0].deviceToAbsoluteTracking.m[2][3], 2.0f), "and the place");
	Check(!poses[1].poseIsValid && !poses[1].deviceIsConnected && poses[2].trackingResult == kTrackingUninitialized, "nothing else is connected");
	FillPoses(nullptr, 3, head);
	Check(true, "no array: nothing written");
}

void TestPacing() {
	std::printf("Pacing\n");
	// A clock of 1000 ticks a second and a 100 Hz display: a beat every 10 ticks.
	Check(NextBeat(1003, 1000, 1000, 100.0f) == 1010, "the next beat after now");
	Check(NextBeat(1010, 1000, 1000, 100.0f) == 1020, "exactly on a beat: the one after");
	Check(NextBeat(1000, 1000, 1000, 100.0f) == 1010, "at the origin: the first beat");
	Check(NextBeat(1019, 1000, 1000, 100.0f) == 1020, "just before a beat");
	// 75 Hz: a period of 13.333 ticks; beats at 13.33, 26.67, 40.
	Check(NextBeat(1014, 1000, 1000, 75.0f) == 1027 && NextBeat(1030, 1000, 1000, 75.0f) == 1040, "a period that is not a whole number of ticks");
	Check(NextBeat(500, 1000, 1000, 100.0f) == 500, "a time before the origin is not waited for");
	Check(NextBeat(1003, 1000, 0, 100.0f) == 1003 && NextBeat(1003, 1000, 1000, 0.0f) == 1003, "no clock or no rate: no wait");
}

}  // namespace

int main() {
	TestInterfaces();
	TestHeadsets();
	TestPoseLines();
	TestPoseScript();
	TestPoses();
	TestPacing();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
