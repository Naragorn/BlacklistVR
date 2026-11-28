// Checks the arithmetic between the headset's space and the engine's
// (vr/VrMath.h). The expected values are worked out by hand in the comments.

#include <cmath>
#include <cstdio>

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

void TestInPose() {
	std::printf("A point of the room in a pose's own axes\n");
	Pose head = YawPose(90.0f * kDegrees);  // turned left: its right is -z, its back +x
	head.position = {1.0f, 2.0f, 3.0f};
	Check(Near(InPose(head, {1.0f, 2.0f, 3.0f}), {0.0f, 0.0f, 0.0f}), "the pose's own place is its origin");
	Check(Near(InPose(head, {0.0f, 2.0f, 3.0f}), {0.0f, 0.0f, -1.0f}), "a metre along -x is a metre ahead of a head turned left");
	Check(Near(InPose(head, {1.0f, 2.5f, 2.0f}), {1.0f, 0.5f, 0.0f}), "along -z is to its right, up stays up");
	Pose eye;
	eye.position = {0.03f, -0.1f, 0.2f};
	Check(Near(InPose(head, Compose(head, eye).position), eye.position), "it undoes Compose for a point");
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

void TestEngineAxes() {
	std::printf("A pose's axes in the engine's space\n");
	// The head at the reference, the camera heading along X: forward X,
	// right Y, up Z.
	EngineAxes axes = AxesInEngine(Pose{}, {100.0f, 200.0f, 50.0f}, 0.0f, 100.0f);
	Check(Near(axes.forward, {1.0f, 0.0f, 0.0f}) && Near(axes.right, {0.0f, 1.0f, 0.0f}) && Near(axes.up, {0.0f, 0.0f, 1.0f}),
	      "a head that looks straight: the camera's axes");
	Check(Near(axes.location, {100.0f, 200.0f, 50.0f}), "at the camera's place");
	// The camera turned a quarter to the right (the engine's sense).
	axes = AxesInEngine(Pose{}, {0.0f, 0.0f, 0.0f}, 90.0f * kDegrees, 100.0f);
	Check(Near(axes.forward, {0.0f, 1.0f, 0.0f}) && Near(axes.right, {-1.0f, 0.0f, 0.0f}), "the camera's heading turns them");
	// The head turned 90 degrees to the left: forward is the camera's left.
	axes = AxesInEngine(YawPose(90.0f * kDegrees), {0.0f, 0.0f, 0.0f}, 0.0f, 100.0f);
	Check(Near(axes.forward, {0.0f, -1.0f, 0.0f}) && Near(axes.right, {1.0f, 0.0f, 0.0f}), "the head's turn on top");
	Pose leaning;
	leaning.position = {0.5f, 0.2f, -1.0f};  // right, up, ahead
	axes = AxesInEngine(leaning, {100.0f, 200.0f, 50.0f}, 0.0f, 100.0f);
	Check(Near(axes.location, {200.0f, 250.0f, 70.0f}), "the head's lean moves the place, in world units");
	// They are what the camera's rotation says.
	const Pose head = Compose(YawPose(-40.0f * kDegrees), PitchPose(-15.0f * kDegrees));
	axes = AxesInEngine(head, {0.0f, 0.0f, 0.0f}, 0.3f, 100.0f);
	const EngineCamera camera = ToEngineCamera(head, {0.0f, 0.0f, 0.0f}, 0.3f, 100.0f);
	Check(RadiansToRotatorUnits(std::asin(axes.forward.z)) == camera.rotation.pitch &&
	          RadiansToRotatorUnits(std::atan2(axes.forward.y, axes.forward.x)) == camera.rotation.yaw,
	      "the forward axis is the direction of the camera's rotation");
}

void TestRotatorUnits() {
	std::printf("Rotator units\n");
	Check(RadiansToRotatorUnits(0.0f) == 0, "zero");
	Check(RadiansToRotatorUnits(3.14159265f) == 32768 && RadiansToRotatorUnits(-3.14159265f) == -32768, "half a turn either way");
	Check(RadiansToRotatorUnits(0.00005f) == 1 && RadiansToRotatorUnits(-0.00005f) == -1, "rounded to the nearest unit, both signs");
}

}  // namespace

int main() {
	TestMatrix();
	TestCompose();
	TestInPose();
	TestAnglePoses();
	TestRelativeTo();
	TestEngineCamera();
	TestEngineAxes();
	TestRotatorUnits();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
