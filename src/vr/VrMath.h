#pragma once

#include <cmath>

#include "game/EngineTypes.h"
#include "vr/OpenVRTypes.h"

namespace blvr::vr {

// The arithmetic between the headset's space and the engine's. Free of the
// game and of OpenVR calls; tests/VrMathTest.cpp runs every function.
//
// Tracking space (OpenVR): x to the right, y up, z towards the wearer's back;
// right-handed, metres. A positive turn about +y is to the left.
// Engine space (Unreal Engine 2 lineage): X forward, Y to the right, Z up;
// left-handed, world units. A positive yaw is to the right, a positive pitch
// up, a positive roll clockwise as the viewer sees it (right ear down).

struct Vec3 {
	float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

// A place and an orientation in tracking space: the three axes of the thing
// (its right, its up, its back) and where it is.
struct Pose {
	Vec3 right{1.0f, 0.0f, 0.0f};
	Vec3 up{0.0f, 1.0f, 0.0f};
	Vec3 back{0.0f, 0.0f, 1.0f};
	Vec3 position;
};

// OpenVR's 3x4 matrix: its columns are the axes and the position.
inline Pose FromMatrix(const openvr::HmdMatrix34& m) {
	Pose pose;
	pose.right = {m.m[0][0], m.m[1][0], m.m[2][0]};
	pose.up = {m.m[0][1], m.m[1][1], m.m[2][1]};
	pose.back = {m.m[0][2], m.m[1][2], m.m[2][2]};
	pose.position = {m.m[0][3], m.m[1][3], m.m[2][3]};
	return pose;
}

inline openvr::HmdMatrix34 ToMatrix(const Pose& pose) {
	openvr::HmdMatrix34 m{};
	const Vec3 columns[4] = {pose.right, pose.up, pose.back, pose.position};
	for (int column = 0; column < 4; ++column) {
		m.m[0][column] = columns[column].x;
		m.m[1][column] = columns[column].y;
		m.m[2][column] = columns[column].z;
	}
	return m;
}

// A direction given in the pose's own axes, in the space the pose lives in.
inline Vec3 Rotate(const Pose& pose, Vec3 v) { return pose.right * v.x + pose.up * v.y + pose.back * v.z; }

// The child pose (given in the parent's axes) in the parent's space: the
// eye in the head becomes the eye in the room.
inline Pose Compose(const Pose& parent, const Pose& child) {
	Pose out;
	out.right = Rotate(parent, child.right);
	out.up = Rotate(parent, child.up);
	out.back = Rotate(parent, child.back);
	out.position = parent.position + Rotate(parent, child.position);
	return out;
}

// A point of the space the pose lives in, in the pose's own axes: what
// Compose does to a point, undone. The plane in the room becomes the plane
// as the head sees it.
inline Vec3 InPose(const Pose& pose, Vec3 point) {
	const Vec3 from = point - pose.position;
	const auto dot = [](Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	return {dot(from, pose.right), dot(from, pose.up), dot(from, pose.back)};
}

// A turn about the vertical, radians, positive to the left.
inline Pose YawPose(float yaw) {
	const float c = std::cos(yaw);
	const float s = std::sin(yaw);
	Pose pose;
	pose.right = {c, 0.0f, -s};
	pose.back = {s, 0.0f, c};
	return pose;
}

// Looking up or down, radians, positive up (a turn about +x).
inline Pose PitchPose(float pitch) {
	const float c = std::cos(pitch);
	const float s = std::sin(pitch);
	Pose pose;
	pose.up = {0.0f, c, s};
	pose.back = {0.0f, -s, c};
	return pose;
}

// Tilting the head sideways, radians, positive to the left (a turn about +z).
inline Pose RollPose(float roll) {
	const float c = std::cos(roll);
	const float s = std::sin(roll);
	Pose pose;
	pose.right = {c, s, 0.0f};
	pose.up = {-s, c, 0.0f};
	return pose;
}

// A head from its three angles: turned, then looking up, then tilted.
inline Pose HeadPose(float yaw, float pitch, float roll, Vec3 position) {
	Pose pose = Compose(YawPose(yaw), Compose(PitchPose(pitch), RollPose(roll)));
	pose.position = position;
	return pose;
}

// The heading of a pose: the turn about the vertical its back axis shows.
// Looking straight up or down has no heading; the answer is then 0.
inline float YawOf(const Pose& pose) {
	if (std::fabs(pose.back.x) < 1e-6f && std::fabs(pose.back.z) < 1e-6f) {
		return 0.0f;
	}
	return std::atan2(pose.back.x, pose.back.z);
}

// The pose as seen from a reference that stands at referencePosition and is
// turned by referenceYaw: what the recenter key sets. The reference is level
// (a heading, no tilt), so the horizon stays the room's.
inline Pose RelativeTo(const Pose& pose, float referenceYaw, Vec3 referencePosition) {
	Pose shifted = pose;
	shifted.position = pose.position - referencePosition;
	return Compose(YawPose(-referenceYaw), shifted);
}

// A tracking-space direction in the engine's axes: forward is -z, right is
// x, up is y.
inline game::Vector ToEngineAxes(Vec3 v) { return {-v.z, v.x, v.y}; }

struct EngineCamera {
	game::Vector location;
	game::Rotator rotation;
};

inline float Clamp(float value, float low, float high) { return value < low ? low : (value > high ? high : value); }

// A pose given relative to the reference, as a place and three axes in the
// engine's space: the game's own camera supplies the place (baseLocation) and
// the heading (baseYaw, radians, the engine's sense) the reference stands
// for, as for ToEngineCamera below.
struct EngineAxes {
	game::Vector location;
	game::Vector forward, right, up;
};

inline EngineAxes AxesInEngine(const Pose& pose, const game::Vector& baseLocation, float baseYaw, float unitsPerMetre) {
	const float c = std::cos(baseYaw);
	const float s = std::sin(baseYaw);
	const auto turn = [c, s](game::Vector v) { return game::Vector{v.x * c - v.y * s, v.x * s + v.y * c, v.z}; };
	EngineAxes axes;
	axes.forward = turn(ToEngineAxes(pose.back * -1.0f));
	axes.right = turn(ToEngineAxes(pose.right));
	axes.up = turn(ToEngineAxes(pose.up));
	const game::Vector offset = turn(ToEngineAxes(pose.position * unitsPerMetre));
	axes.location = {baseLocation.x + offset.x, baseLocation.y + offset.y, baseLocation.z + offset.z};
	return axes;
}

inline SInt32 RadiansToRotatorUnits(float radians) {
	const float units = radians * (game::kRotatorUnitsPerTurn / (2.0f * game::kPi));
	return static_cast<SInt32>(units >= 0.0f ? units + 0.5f : units - 0.5f);
}

// The engine camera for a pose given relative to the reference: the game's
// own camera supplies the place (baseLocation) and the heading (baseYaw,
// radians, the engine's sense) the reference stands for; the pose adds the
// head's turn, tilt and lean and the eye's offset on top.
inline EngineCamera ToEngineCamera(const Pose& pose, const game::Vector& baseLocation, float baseYaw,
                                   float unitsPerMetre) {
	const EngineAxes axes = AxesInEngine(pose, baseLocation, baseYaw, unitsPerMetre);
	const game::Vector& forward = axes.forward;
	const game::Vector& right = axes.right;
	const game::Vector& up = axes.up;

	EngineCamera camera;
	camera.location = axes.location;
	// The engine's rotation matrix (pitch p, yaw y, roll r) has
	//   forward = (cos p cos y, cos p sin y, sin p), right.z = -sin r cos p, up.z = cos r cos p.
	camera.rotation.pitch = RadiansToRotatorUnits(std::asin(Clamp(forward.z, -1.0f, 1.0f)));
	camera.rotation.yaw = RadiansToRotatorUnits(std::atan2(forward.y, forward.x));
	camera.rotation.roll = RadiansToRotatorUnits(std::atan2(-right.z, up.z));
	return camera;
}

}  // namespace blvr::vr
