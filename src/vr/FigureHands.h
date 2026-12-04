#pragma once

#include <cmath>

#include "core/Types.h"
#include "vr/BoneMath.h"

namespace blvr::vr {

// The figure's fingers curled as much as the player's: the runtime says for
// each finger how far it is closed, 0 open .. 1 closed (READ: the protocol's
// world.rs, Fingers, "Thumb, index, middle, ring, pinky"). Pure; the caller
// is vr/FigureBonesGame.cpp.
//
// A finger of the figure is three bones from its knuckle (its skeleton's
// LeftFinger1, LeftFinger11, LeftFinger12 ...; docs/engine.md, "The bones of a
// figure"). Each of the first two is turned so the bone after it points where
// a finger curled that far points: from the hand's own way (along, towards
// the fingers) bent about the line of the knuckles towards the palm, a share
// of the curl at each joint. The last bone goes with the second. What the
// game's animation had (a grip on its weapon) is not kept.

// How far each joint bends at a full curl, radians: the knuckle 80 degrees,
// the middle joint some 97, the last 69.
inline float CurlAngle(int joint, float curl) {
	static const float kMost[3] = {1.4f, 1.7f, 1.2f};
	const float share = curl < 0.0f ? 0.0f : curl > 1.0f ? 1.0f : curl;
	return joint >= 0 && joint < 3 ? kMost[joint] * share : 0.0f;
}

// Turns bones chain[from..2] about the place of chain[from].
inline void TurnChain(WorldBone* bones, const int chain[3], int from, Quat turn) {
	const game::Vector pivot = bones[chain[from]].place;
	for (int i = from; i < 3; ++i) {
		WorldBone& bone = bones[chain[i]];
		bone.place = pivot + Rotate(turn, bone.place - pivot);
		bone.turn = NormalizedTurn(Mul(turn, bone.turn));
	}
}

// `chain`: the finger's three bones, knuckle first (-1: not found - then
// nothing is changed). `along`, `thumb`: the hand's Y and Z in the engine's
// space (vr/FigureArms.h); `palm`: the side the palm faces.
inline void CurlFinger(WorldBone* bones, UInt32 count, const int chain[3], game::Vector along, game::Vector thumb, game::Vector palm,
                       float curl) {
	for (int i = 0; i < 3; ++i) {
		if (chain[i] < 0 || static_cast<UInt32>(chain[i]) >= count) {
			return;
		}
	}
	const game::Vector y = Normalized(along);
	const game::Vector z = Normalized(thumb - y * Dot(thumb, y));
	game::Vector p = palm - y * Dot(palm, y);
	p = Normalized(p - z * Dot(p, z));
	if (Length(y) < 0.5f || Length(p) < 0.5f) {
		return;
	}
	float angle = 0.0f;
	for (int j = 0; j < 2; ++j) {
		angle += CurlAngle(j, curl);
		const game::Vector wanted = y * std::cos(angle) + p * std::sin(angle);
		const game::Vector now = Normalized(bones[chain[j + 1]].place - bones[chain[j]].place);
		if (Length(now) > 0.5f) {
			TurnChain(bones, chain, j, FromTo(now, wanted));
		}
	}
}

}  // namespace blvr::vr
