// Checks the arithmetic between the headset's space and the engine's
// (vr/VrMath.h, vr/EyeProjection.h). The expected values are worked out by
// hand in the comments.

#include <cmath>
#include <cstdio>

#include "vr/EyeProjection.h"
#include "vr/VrMath.h"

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
bool Near(blvr::vr::Vec3 a, blvr::vr::Vec3 b) { return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z); }
bool Near(blvr::game::Vector a, blvr::game::Vector b, float tolerance = 1e-3f) {
	return Near(a.x, b.x, tolerance) && Near(a.y, b.y, tolerance) && Near(a.z, b.z, tolerance);
}

using namespace blvr::vr;
using blvr::game::Rotator;
using blvr::game::Vector;

constexpr float kDegrees = 3.14159265358979f / 180.0f;


void TestMatrix() {
	std::printf("Matrix\n");
	blvr::vr::openvr::HmdMatrix34 m{};
	// columns: right (1,2,3), up (4,5,6), back (7,8,9), position (10,11,12)
	const float rows[3][4] = {{1, 4, 7, 10}, {2, 5, 8, 11}, {3, 6, 9, 12}};
	for (int r = 0; r < 3; ++r)
		for (int c = 0; c < 4; ++c) m.m[r][c] = rows[r][c];
	const Pose pose = FromMatrix(m);
	Check(Near(pose.right, {1, 2, 3}) && Near(pose.up, {4, 5, 6}) && Near(pose.back, {7, 8, 9}), "the columns are the axes");
	Check(Near(pose.position, {10, 11, 12}), "the fourth column is the position");
	const blvr::vr::openvr::HmdMatrix34 back = ToMatrix(pose);
	bool same = true;
	for (int r = 0; r < 3; ++r)
		for (int c = 0; c < 4; ++c) same = same && back.m[r][c] == m.m[r][c];
	Check(same, "and back again");
}

void TestCompose() {
	std::printf("Compose\n");
	// A head turned 90 degrees to the left at (1, 2, 3); the right eye 0.03 m
	// to the head's right. Turned left, the head's right points along -z...
	// YawPose(90): right = (0, 0, -1). So the eye is at (1, 2, 3 - 0.03).
	Pose head = YawPose(90.0f * kDegrees);
	head.position = {1.0f, 2.0f, 3.0f};
	Pose eye;
	eye.position = {0.03f, 0.0f, 0.0f};
	const Pose inRoom = Compose(head, eye);
	Check(Near(inRoom.position, {1.0f, 2.0f, 2.97f}), "the eye's offset turns with the head");
	Check(Near(inRoom.back, {1.0f, 0.0f, 0.0f}) && Near(inRoom.right, {0.0f, 0.0f, -1.0f}), "the eye looks where the head looks");

	Check(Near(YawOf(YawPose(0.7f)), 0.7f) && Near(YawOf(YawPose(-2.0f)), -2.0f), "the heading of a turned pose");
	Check(Near(YawOf(Compose(YawPose(0.5f), PitchPose(0.4f))), 0.5f), "a pitch does not change the heading");
	Pose up;
	up.back = {0.0f, -1.0f, 0.0f};
	Check(YawOf(up) == 0.0f, "looking straight up has no heading");
}

void TestAnglePoses() {
	std::printf("Angle poses\n");
	// Looking 90 degrees up: forward (-back) points up, the head's up points back.
	const Pose up = PitchPose(90.0f * kDegrees);
	Check(Near(up.back * -1.0f, {0.0f, 1.0f, 0.0f}) && Near(up.up, {0.0f, 0.0f, 1.0f}), "a pitch of 90 degrees looks up");
	// Tilted 90 degrees to the left: the head's right points up, its up to the left.
	const Pose left = RollPose(90.0f * kDegrees);
	Check(Near(left.right, {0.0f, 1.0f, 0.0f}) && Near(left.up, {-1.0f, 0.0f, 0.0f}), "a roll of 90 degrees tilts to the left");
	// Turned left, then looking up: forward is up-left of the room's forward.
	const Pose head = HeadPose(90.0f * kDegrees, 45.0f * kDegrees, 0.0f, {1.0f, 2.0f, 3.0f});
	Check(Near(head.back * -1.0f, {-0.70711f, 0.70711f, 0.0f}), "yaw is applied first, pitch in the turned head");
	Check(Near(head.position, {1.0f, 2.0f, 3.0f}), "the position is the head's own");
}

void TestRelativeTo() {
	std::printf("RelativeTo\n");
	// The reference turned 90 degrees left at (5, 0, 5). A head with the same
	// turn, 1 m further along the reference's forward (forward of a 90-left
	// turn is -x): at (4, 1.7, 5).
	Pose head = YawPose(90.0f * kDegrees);
	head.position = {4.0f, 1.7f, 5.0f};
	const Pose relative = RelativeTo(head, 90.0f * kDegrees, {5.0f, 0.0f, 5.0f});
	Check(Near(relative.back, {0.0f, 0.0f, 1.0f}) && Near(relative.right, {1.0f, 0.0f, 0.0f}), "the reference's turn is taken out");
	Check(Near(relative.position, {0.0f, 1.7f, -1.0f}), "one metre in front of the reference is z = -1");
}

void TestEngineCamera() {
	std::printf("Engine camera\n");
	const Vector base{10.0f, 20.0f, 30.0f};

	EngineCamera camera = ToEngineCamera(Pose{}, base, 0.0f, 100.0f);
	Check(camera.rotation.pitch == 0 && camera.rotation.yaw == 0 && camera.rotation.roll == 0, "no head turn: no rotation");
	Check(Near(camera.location, base), "no lean: the game's own place");

	// 90 degrees to the left is yaw -16384 in the engine.
	camera = ToEngineCamera(YawPose(90.0f * kDegrees), base, 0.0f, 100.0f);
	Check(camera.rotation.yaw == -16384 && camera.rotation.pitch == 0 && camera.rotation.roll == 0, "a turn to the left is a negative yaw");

	// Looking up 30 degrees: 30 / 360 * 65536 = 5461.33.
	camera = ToEngineCamera(PitchPose(30.0f * kDegrees), base, 0.0f, 100.0f);
	Check(camera.rotation.pitch == 5461 && camera.rotation.yaw == 0 && camera.rotation.roll == 0, "looking up is a positive pitch");

	// Tilting the head 20 degrees to the left: 20 / 360 * 65536 = 3640.89, negative in the engine.
	camera = ToEngineCamera(RollPose(20.0f * kDegrees), base, 0.0f, 100.0f);
	Check(camera.rotation.roll == -3641 && camera.rotation.yaw == 0 && camera.rotation.pitch == 0, "a tilt to the left is a negative roll");

	// Yaw, pitch and roll together come back as the same three angles: the
	// head turned 40 left, looking 25 up, tilted 10 left.
	const Pose combined = Compose(YawPose(40.0f * kDegrees), Compose(PitchPose(25.0f * kDegrees), RollPose(10.0f * kDegrees)));
	camera = ToEngineCamera(combined, base, 0.0f, 100.0f);
	Check(camera.rotation.yaw == -7282 && camera.rotation.pitch == 4551 && camera.rotation.roll == -1820,
	      "yaw 40 left, pitch 25 up, roll 10 left as -7282, 4551, -1820");

	// The game's heading turns everything: with the game facing 90 degrees to
	// the right (+Y), a head looking straight ahead has yaw +16384.
	camera = ToEngineCamera(Pose{}, base, 90.0f * kDegrees, 100.0f);
	Check(camera.rotation.yaw == 16384, "the game's heading is the head's zero");

	// A lean: 0.1 m forward, 0.2 m to the right, 0.3 m up is (10, 20, 30)
	// units; with the game facing +Y, forward is +Y and right is -X.
	Pose lean;
	lean.position = {0.2f, 0.3f, -0.1f};
	camera = ToEngineCamera(lean, base, 0.0f, 100.0f);
	Check(Near(camera.location, {20.0f, 40.0f, 60.0f}), "a lean in metres becomes world units");
	camera = ToEngineCamera(lean, base, 90.0f * kDegrees, 100.0f);
	Check(Near(camera.location, {10.0f - 20.0f, 20.0f + 10.0f, 60.0f}), "the lean turns with the game's heading");

	// Straight up: the pitch is clamped to a quarter turn.
	Pose zenith;
	zenith.back = {0.0f, -1.0f, 0.0f};
	zenith.up = {0.0f, 0.0f, 1.0f};
	camera = ToEngineCamera(zenith, base, 0.0f, 100.0f);
	Check(camera.rotation.pitch == 16384, "looking straight up is a quarter turn of pitch");
}

void TestRotatorUnits() {
	std::printf("Rotator units\n");
	Check(RadiansToRotatorUnits(0.0f) == 0, "zero");
	Check(RadiansToRotatorUnits(3.14159265f) == 32768 && RadiansToRotatorUnits(-3.14159265f) == -32768, "half a turn either way");
	Check(RadiansToRotatorUnits(0.00005f) == 1 && RadiansToRotatorUnits(-0.00005f) == -1, "rounded to the nearest unit, both signs");
}

void TestFrustum() {
	std::printf("Frustum\n");
	EngineFrustum f = ToEngineFrustum({-1.0f, 1.0f, -1.0f, 1.0f}, 1.0f);
	Check(Near(f.fovDegrees, 90.0f) && Near(f.left, -1.0f) && Near(f.right, 1.0f) && Near(f.top, 1.0f) && Near(f.bottom, -1.0f),
	      "a symmetric square frustum is 90 degrees and the whole rectangle");

	// The Bigscreen Beyond's left eye in a 16:9 frame:
	//   reference = 1.1516, fov = 2 atan(1.1516) = 98.057 degrees
	//   right = 0.8250 / 1.1516 = 0.71640
	//   vertical reference = 1.1516 / (16/9) = 0.647775
	//   top = 0.8165 / 0.647775 = 1.26047 (raw bottom is the upper edge)
	//   bottom = -1.1646 / 0.647775 = -1.79785
	f = ToEngineFrustum({-1.1516f, 0.8250f, -1.1646f, 0.8165f}, 16.0f / 9.0f);
	Check(Near(f.fovDegrees, 98.057f, 0.01f), "the reference field of view covers the wider side");
	Check(Near(f.left, -1.0f) && Near(f.right, 0.71640f), "the narrower side is a fraction of it");
	Check(Near(f.top, 1.26047f, 2e-4f) && Near(f.bottom, -1.79785f, 2e-4f), "the vertical pair swaps names and scales by the aspect");

	// The right eye mirrors: the right side is the wider one.
	f = ToEngineFrustum({-0.8419f, 1.1417f, -1.1572f, 0.8309f}, 1.0f);
	Check(Near(f.right, 1.0f) && Near(f.left, -0.8419f / 1.1417f), "the wider side is the reference on either side");

	// What the engine makes of it (0x0162B590): the horizontal scale is
	// 2 / ((R - L) * t) and the offset (R + L) / (L - R); they must be the
	// eye's own 2 / (r - l) and -(r + l) / (r - l).
	const RawProjection raw{-1.1516f, 0.8250f, -1.1646f, 0.8165f};
	f = ToEngineFrustum(raw, 1.5f);
	const float t = std::tan(f.fovDegrees * 0.5f * kDegrees);
	Check(Near(2.0f / ((f.right - f.left) * t), 2.0f / (raw.right - raw.left)), "the engine's horizontal scale is the eye's");
	Check(Near((f.right + f.left) / (f.left - f.right), -(raw.right + raw.left) / (raw.right - raw.left)), "and its horizontal offset");
	Check(Near((2.0f / (f.top - f.bottom)) * (1.0f / t) * 1.5f, 2.0f / (raw.bottom - raw.top)), "the vertical scale");
	Check(Near((f.bottom + f.top) / (f.bottom - f.top), -(raw.bottom + raw.top) / (raw.bottom - raw.top)), "and the vertical offset");

	EngineFrustum none = ToEngineFrustum({0.0f, 0.0f, -1.0f, 1.0f}, 1.0f);
	Check(Near(none.fovDegrees, 90.0f) && Near(none.right, 1.0f), "a frustum without width falls back to the plain one");
	none = ToEngineFrustum({-1.0f, 1.0f, -1.0f, 1.0f}, 0.0f);
	Check(Near(none.fovDegrees, 90.0f) && Near(none.top, 1.0f), "and so does a frame without an aspect");
}

}  // namespace

int main() {
	TestMatrix();
	TestCompose();
	TestAnglePoses();
	TestRelativeTo();
	TestEngineCamera();
	TestRotatorUnits();
	TestFrustum();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
