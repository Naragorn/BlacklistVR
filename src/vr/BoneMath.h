#pragma once

#include <cmath>

#include "core/Types.h"
#include "game/EngineTypes.h"
#include "vr/HandWeapon.h"

namespace blvr::vr {

// Turns and places of the game's bones, in the engine's space. Pure.
//
// A bone's turn is a quaternion x, y, z, w: the turn that takes the bone's
// own axes to the matrix whose columns are them in the world (vr/HandWeapon.h,
// QuatOfAxes, MEASURED with the weapon in the hand). So a product a * b turns
// by b first, then by a.

struct Quat {
	float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};

// A bone in the world as the game keeps it (game/EngineLayout.h,
// kModelWorldBones): its turn, its place, its scale, 30h bytes.
struct WorldBone {
	Quat turn;
	game::Vector place{0.0f, 0.0f, 0.0f};
	float scale[3] = {1.0f, 1.0f, 1.0f};
	UInt32 spare[2] = {0, 0};
};
static_assert(sizeof(WorldBone) == 0x30, "a bone in the world is 30h bytes");

inline game::Vector operator+(game::Vector a, game::Vector b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline game::Vector operator-(game::Vector a, game::Vector b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline game::Vector operator*(game::Vector a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(game::Vector a, game::Vector b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline game::Vector Cross(game::Vector a, game::Vector b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Length(game::Vector a) { return std::sqrt(Dot(a, a)); }
// Of length 1; a vector of no length stays one.
inline game::Vector Normalized(game::Vector a) {
	const float length = Length(a);
	return length > 1e-6f ? a * (1.0f / length) : game::Vector{0.0f, 0.0f, 0.0f};
}

inline Quat Mul(Quat a, Quat b) {
	return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
	        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat Conj(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Quat NormalizedTurn(Quat q) {
	const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
	return length > 1e-6f ? Quat{q.x / length, q.y / length, q.z / length, q.w / length} : Quat{};
}

inline game::Vector Rotate(Quat q, game::Vector v) {
	const game::Vector u{q.x, q.y, q.z};
	const game::Vector t = Cross(u, v) * 2.0f;
	return v + t * q.w + Cross(u, t);
}

// The turn whose matrix has these columns (at right angles, of length 1, the
// third the cross product of the first two).
inline Quat OfColumns(game::Vector x, game::Vector y, game::Vector z) {
	float q[4];
	QuatOfAxes(x, y, z, q);
	return NormalizedTurn({q[0], q[1], q[2], q[3]});
}

// The shortest turn that takes direction `from` to `to` (both of length 1).
inline Quat FromTo(game::Vector from, game::Vector to) {
	const float d = Dot(from, to);
	if (d < -0.9999f) {
		// Half a turn about any axis at right angles to `from`.
		game::Vector axis = Cross(from, game::Vector{1.0f, 0.0f, 0.0f});
		if (Length(axis) < 1e-3f) {
			axis = Cross(from, game::Vector{0.0f, 1.0f, 0.0f});
		}
		axis = Normalized(axis);
		return {axis.x, axis.y, axis.z, 0.0f};
	}
	const game::Vector c = Cross(from, to);
	return NormalizedTurn({c.x, c.y, c.z, 1.0f + d});
}

// Turns the marked bones by `turn` about `pivot`: their places and their own
// axes, as one rigid piece.
inline void TurnBones(WorldBone* bones, const bool* under, UInt32 count, Quat turn, game::Vector pivot) {
	for (UInt32 i = 0; i < count; ++i) {
		if (under[i]) {
			bones[i].place = pivot + Rotate(turn, bones[i].place - pivot);
			bones[i].turn = NormalizedTurn(Mul(turn, bones[i].turn));
		}
	}
}

}  // namespace blvr::vr
