// What of the figure comes nearest the eyes (vr/FigureNear.h).

#include <cmath>
#include <cstdio>

#include "vr/FigureNear.h"

using namespace blvr;
using namespace blvr::vr;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

WorldBone At(float x, float y, float z) {
	WorldBone b;
	b.place = {x, y, z};
	return b;
}

void Segment() {
	std::printf("A point's distance from a bone's segment\n");
	const game::Vector a{0.0f, 0.0f, 0.0f}, b{10.0f, 0.0f, 0.0f};
	Check(Near(SegmentDistance({5.0f, 3.0f, 0.0f}, a, b), 3.0f), "beside the segment: straight across to it");
	Check(Near(SegmentDistance({-4.0f, 3.0f, 0.0f}, a, b), 5.0f), "before its start: to the start");
	Check(Near(SegmentDistance({13.0f, 4.0f, 0.0f}, a, b), 5.0f), "past its end: to the end");
	Check(Near(SegmentDistance({3.0f, 4.0f, 0.0f}, a, a), 5.0f), "a segment of no length: to its point");
}

// Root 0 at the feet, the neck 1 under the eyes, the head 2 (hidden), an
// arm 3 -> 4 and the other 5 -> 6, all hanging off the neck.
struct Body {
	WorldBone bones[7];
	SInt16 parents[7] = {-1, 0, 1, 1, 3, 1, 5};
	SInt16 groups[7] = {kNearRest, kNearRest, kNearSkip, kNearLeftArm, kNearLeftArm, kNearRightArm, kNearRightArm};
	Body() {
		bones[0] = At(0.0f, 0.0f, 0.0f);
		bones[1] = At(0.0f, 0.0f, 140.0f);
		bones[2] = At(0.0f, -8.0f, 158.0f);
		bones[3] = At(-20.0f, 0.0f, 140.0f);
		bones[4] = At(-25.0f, 10.0f, 110.0f);
		bones[5] = At(20.0f, 0.0f, 140.0f);
		bones[6] = At(25.0f, 10.0f, 110.0f);
	}
};

void Groups() {
	std::printf("The nearest segment to the eyes, for the body, each arm\n");
	Body body;
	const game::Vector eyes{0.0f, 0.0f, 160.0f};
	NearBone out[kNearGroups];
	NearestByGroup(body.bones, body.parents, 7, body.groups, eyes, out);
	Check(out[kNearRest].bone == 1 && Near(out[kNearRest].distance, 20.0f), "the body: the neck's segment, 20 under the eyes");
	Check(out[kNearLeftArm].bone == 3 && Near(out[kNearLeftArm].distance, 20.0f), "the left arm: its shoulder's segment, from the neck");
	Check(out[kNearRightArm].bone == 5, "the right arm: its shoulder's segment");

	// The left hand brought up before the eyes: its forearm passes 4 before them.
	body.bones[4] = At(0.0f, 4.0f, 160.0f);
	NearestByGroup(body.bones, body.parents, 7, body.groups, eyes, out);
	// The segment's nearest point lies a little short of the hand: 3.96.
	Check(out[kNearLeftArm].bone == 4 && out[kNearLeftArm].distance > 3.9f && out[kNearLeftArm].distance < 4.0f,
	      "an arm before the eyes: its segment, under 4 away");
	Check(out[kNearRest].bone == 1, "the body is as it was");
}

void Skipped() {
	std::printf("What is not looked at\n");
	Body body;
	const game::Vector eyes{0.0f, -8.0f, 158.0f};
	NearBone out[kNearGroups];
	NearestByGroup(body.bones, body.parents, 7, body.groups, eyes, out);
	Check(out[kNearRest].bone == 1 && out[kNearRest].distance > 1.0f, "the hidden head's segment is never the nearest, eyes on it");

	body.parents[4] = 9;  // a parent past the end: the bone's own place
	body.bones[4] = At(0.0f, -8.0f, 150.0f);
	NearestByGroup(body.bones, body.parents, 7, body.groups, eyes, out);
	Check(out[kNearLeftArm].bone == 4 && Near(out[kNearLeftArm].distance, 8.0f), "no parent to reach: its own place");

	SInt16 none[7] = {kNearSkip, kNearSkip, kNearSkip, kNearSkip, kNearSkip, kNearSkip, kNearSkip};
	NearestByGroup(body.bones, body.parents, 7, none, eyes, out);
	Check(out[kNearRest].bone == -1 && out[kNearLeftArm].bone == -1 && out[kNearRightArm].bone == -1, "all skipped: none in any group");

	NearestByGroup(body.bones, body.parents, kMostBones + 1, body.groups, eyes, out);
	Check(out[kNearRest].bone == -1, "more bones than a model has: none");
}

}  // namespace

int main() {
	Segment();
	Groups();
	Skipped();
	std::printf(g_failed == 0 ? "all passed\n" : "%d FAILED\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
