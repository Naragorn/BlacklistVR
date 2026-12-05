#pragma once

#include "core/Types.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// The goggles switched by hand ([VR] GogglesGesture): the off hand held
// before the eyes a moment - as if at the goggles on the forehead - and
// pulled down presses the goggles' button (the directional pad's up; READ in
// two guides, docs/engine.md "What the pad's buttons do"). The off hand
// only: the gun hand comes near the face with every aim of the long gun. A
// hand that sweeps past the face - to the top of the head for cover, to the
// shoulder for the long gun - does not stay a moment, and a hand that sinks
// slowly is no pull. Pure; the caller is vr/GogglesGestureGame.cpp.

// Where the hand is held, from the head (metres, the head's own frame).
constexpr float kGogglesAheadMin = 0.02f, kGogglesAheadMax = 0.22f;
constexpr float kGogglesSideMax = 0.12f;
constexpr float kGogglesUpMin = -0.06f, kGogglesUpMax = 0.14f;
constexpr UInt32 kGogglesHoldMs = 200;   // held there this long
constexpr float kGogglesPullMetres = 0.12f;  // then pulled down this far
constexpr UInt32 kGogglesPullMs = 500;       // within this long of being highest
constexpr UInt32 kGogglesLeftMs = 700;       // still a pull this long after the hand left the place
constexpr UInt32 kGogglesPressMs = 100;
constexpr UInt32 kGogglesPauseMs = 1000;

// The hand from the head in the head's frame: ahead, to its right, up.
struct HandFromHead {
	float ahead = 0.0f, side = 0.0f, up = 0.0f;
};

inline HandFromHead HandFromHeadOf(const Pose& head, const Vec3& hand) {
	const Vec3 d = hand - head.position;
	const auto dot = [](const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	return {-dot(d, head.back), dot(d, head.right), dot(d, head.up)};
}

// The runtime's body's head joint is the head's pivot, under and behind the
// eyes: 4.6 cm and 8.7 cm at the reference size, scaled with the body (READ:
// the framework's ik params.rs, head_pivot, and skeleton.rs, eye_to_head).
constexpr float kPivotUnderEyes = 0.046f, kPivotBehindEyes = 0.087f;

// The hand from the eyes, given the head joint's pose and the body's scale.
inline HandFromHead HandFromEyesOf(const Pose& headJoint, const Vec3& hand, float scale) {
	const float s = scale > 0.0f ? scale : 1.0f;
	Pose eyes = headJoint;
	eyes.position = headJoint.position + headJoint.up * (kPivotUnderEyes * s) - headJoint.back * (kPivotBehindEyes * s);
	return HandFromHeadOf(eyes, hand);
}

struct GogglesInput {
	bool known = false;     // the head and the off hand are tracked
	bool handFree = false;  // the off hand holds nothing
	HandFromHead hand;
	UInt32 nowMs = 0;
};

class GogglesGesture {
public:
	// Whether the goggles' button is down now.
	bool Step(const GogglesInput& in) {
		const bool pressing = pressed_ && in.nowMs - pressFrom_ < kGogglesPressMs;
		if (pressing || !in.known || !in.handFree || (pressed_ && in.nowMs - pressFrom_ < kGogglesPauseMs)) {
			held_ = armed_ = false;
			return pressing;
		}
		const HandFromHead& h = in.hand;
		const bool there = h.ahead >= kGogglesAheadMin && h.ahead <= kGogglesAheadMax && h.side >= -kGogglesSideMax &&
		                   h.side <= kGogglesSideMax && h.up >= kGogglesUpMin && h.up <= kGogglesUpMax;
		if (there) {
			lastThere_ = in.nowMs;
			if (!held_) {
				held_ = true;
				heldFrom_ = in.nowMs;
			}
			armed_ = armed_ || in.nowMs - heldFrom_ >= kGogglesHoldMs;
		} else {
			held_ = false;
		}
		if (!armed_) {
			top_ = h.up;
			topAt_ = in.nowMs;
			return false;
		}
		if (!there && in.nowMs - lastThere_ > kGogglesLeftMs) {
			armed_ = false;
			return false;
		}
		if (h.up >= top_ - 0.01f) {
			top_ = h.up > top_ ? h.up : top_;
			topAt_ = in.nowMs;
		}
		if (top_ - h.up >= kGogglesPullMetres && in.nowMs - topAt_ <= kGogglesPullMs && h.ahead > -0.05f) {
			pressed_ = true;
			pressFrom_ = in.nowMs;
			held_ = armed_ = false;
			return true;
		}
		return false;
	}

private:
	bool held_ = false, armed_ = false, pressed_ = false;
	UInt32 heldFrom_ = 0, lastThere_ = 0, topAt_ = 0, pressFrom_ = 0;
	float top_ = 0.0f;
};

}  // namespace blvr::vr
