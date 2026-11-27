#pragma once

#include "core/Types.h"
#include "vr/OpenVRTypes.h"

namespace blvr::vr {

// How a game tick becomes pictures for the two eyes.
//
// The engine draws a view one render after the view was submitted: what a
// render presents is the view of the render BEFORE it, whichever tick that
// was in (measured 2026-11-27, run win-eye-mark: the left eye's camera alone
// lifted, and the lift shows in the picture presented while the right eye's
// view is submitted; docs/engine.md "A view behind"). A render with no view
// in it moves nothing along. So a tick is a row of renders, each submitting
// a view and presenting the one before:
//
// Stereo (the default): three renders a tick - the left eye's view, the
// right eye's, and a flush: a view of nothing, submitted only to bring the
// right eye's picture out in the same tick. Both eyes' pictures are of this
// tick's world and this tick's head pose. The first render presents the
// flush of the tick before, which nobody is shown.
//
// AER (alternate eye rendering): one render a tick, the eyes taking turns.
// Each render presents the eye submitted the tick before; the other eye
// keeps its older picture. Both go to the compositor with the head pose they
// were submitted with, so it turns them to where the head is now. A third
// of the rendering work, at the price of pictures a tick and two ticks old -
// things that move look doubled.
//
// Pure decisions; tests/StereoPlanTest.cpp.
enum class StereoMode : UInt8 { Stereo, Aer };

// What a render submits: an eye's view (openvr::kEyeLeft, kEyeRight) or the
// flush. kNoEye: no eye's.
constexpr int kViewFlush = 2;
constexpr int kNoEye = -1;

struct TickPlan {
	int views[3] = {openvr::kEyeLeft, openvr::kEyeRight, kViewFlush};
	UInt32 count = 3;
};

inline TickPlan PlanTick(StereoMode mode, UInt32 tick) {
	TickPlan plan;
	if (mode == StereoMode::Aer) {
		plan.count = 1;
		plan.views[0] = (tick & 1) == 0 ? openvr::kEyeLeft : openvr::kEyeRight;
		plan.views[1] = plan.views[2] = plan.views[0];
	}
	return plan;
}

// Which eye's picture a render presents, from the view the render before it
// submitted: that view's eye, or none after the flush and at the very start.
inline int ShownEye(int previousView) {
	return previousView == openvr::kEyeLeft || previousView == openvr::kEyeRight ? previousView : kNoEye;
}

// The far plane of the flush's view: just behind its near plane, so that
// nothing of the world lies in what it sees and drawing it costs next to
// nothing. Half as far again as the near plane, and never at it - a frustum
// with no depth is not one.
inline float FlushFarPlane(float nearPlane) {
	const float plane = nearPlane > 0.01f ? nearPlane : 0.01f;
	return plane * 1.5f;
}

// The monitor window shows the left eye's pictures and nothing else: one
// steady view for whoever watches, in either mode.
inline bool GoesToMonitor(int eye) { return eye == openvr::kEyeLeft; }

// How an eye's picture is handed to the compositor at the end of a tick.
enum class SubmitKind : UInt8 {
	Nothing,   // the eye has no picture yet
	Fresh,     // rendered this tick with this tick's pose
	WithPose,  // an older picture, together with the pose it was rendered with
};

// ofThisTicksPose: the eye's picture shows a view submitted with this tick's
// head pose. hasPicture: its texture holds a picture at all.
inline SubmitKind PlanSubmit(bool ofThisTicksPose, bool hasPicture) {
	if (!hasPicture) {
		return SubmitKind::Nothing;
	}
	return ofThisTicksPose ? SubmitKind::Fresh : SubmitKind::WithPose;
}

// "stereo" or "aer", in any case; anything else is the default, and *known
// says whether the text was one of the two.
inline StereoMode StereoModeByName(const char* name, bool* known) {
	const auto same = [](const char* a, const char* b) {
		for (; *a != 0 && *b != 0; ++a, ++b) {
			const char x = *a >= 'A' && *a <= 'Z' ? static_cast<char>(*a - 'A' + 'a') : *a;
			if (x != *b) {
				return false;
			}
		}
		return *a == *b;
	};
	*known = true;
	if (name != nullptr && same(name, "aer")) {
		return StereoMode::Aer;
	}
	if (name == nullptr || !same(name, "stereo")) {
		*known = false;
	}
	return StereoMode::Stereo;
}

inline const char* StereoModeName(StereoMode mode) { return mode == StereoMode::Aer ? "AER" : "Stereo"; }

}  // namespace blvr::vr
