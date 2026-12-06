#pragma once

#include "core/Types.h"
#include "vr/BoneMath.h"
#include "vr/FigureBones.h"

namespace blvr::vr {

// What of the figure comes nearest the eyes, for the log ([Debug] NearLog):
// in first person the view stands in the figure's eyes (vr/ViewBase.h), and
// a part of it that comes close before them is drawn across the picture. A
// bone stands for the segment from its parent to it - the stretch of the
// mesh it carries - so an arm passing before the eyes is seen even where no
// joint of it is near.
//
// Pure; tests/FigureNearTest.cpp.

// How far `p` is from the segment between `a` and `b`.
inline float SegmentDistance(game::Vector p, game::Vector a, game::Vector b) {
	const game::Vector ab = b - a;
	const float squared = Dot(ab, ab);
	float t = squared > 1e-6f ? Dot(p - a, ab) / squared : 0.0f;
	t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
	return Length(p - (a + ab * t));
}

// The groups a bone is looked at in; kNearSkip for one not looked at (the
// head, hidden in first person).
constexpr SInt16 kNearSkip = -1;
constexpr SInt16 kNearRest = 0;
constexpr SInt16 kNearLeftArm = 1;
constexpr SInt16 kNearRightArm = 2;
constexpr int kNearGroups = 3;

struct NearBone {
	int bone = -1;  // the segment's bone (its end away from the parent); -1: none in the group
	float distance = 0.0f;
};

// The nearest segment to `eyes` in each group. A bone without a parent in
// the model - the root, a parent past the end - is its own place.
inline void NearestByGroup(const WorldBone* bones, const SInt16* parents, UInt32 count, const SInt16* groups, game::Vector eyes,
                           NearBone* out) {
	for (int g = 0; g < kNearGroups; ++g) {
		out[g] = {};
	}
	if (bones == nullptr || parents == nullptr || groups == nullptr || count > kMostBones) {
		return;
	}
	for (UInt32 i = 0; i < count; ++i) {
		const int g = groups[i];
		if (g < 0 || g >= kNearGroups) {
			continue;
		}
		const int parent = parents[i];
		const game::Vector from = parent >= 0 && static_cast<UInt32>(parent) < count ? bones[parent].place : bones[i].place;
		const float d = SegmentDistance(eyes, from, bones[i].place);
		if (out[g].bone < 0 || d < out[g].distance) {
			out[g] = {static_cast<int>(i), d};
		}
	}
}

}  // namespace blvr::vr
