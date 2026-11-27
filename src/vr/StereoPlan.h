#pragma once

#include "core/Types.h"
#include "vr/OpenVRTypes.h"

namespace blvr::vr {

// How a game tick becomes pictures for the two eyes.
//
// Stereo (the default): every tick the world is rendered twice, once from
// each eye, and both pictures go to the headset fresh.
//
// AER (alternate eye rendering): every tick the world is rendered once, the
// eyes taking turns. The eye that is not rendered keeps its picture from the
// tick before and is submitted again with the head pose it was rendered
// with, so the compositor turns it to where the head is now. Half the
// rendering work, at the price of an eye that is a tick old - things that
// move look doubled.
//
// Pure decisions; tests/StereoPlanTest.cpp.
enum class StereoMode : UInt8 { Stereo, Aer };

struct TickPlan {
	int eyes[2] = {openvr::kEyeLeft, openvr::kEyeRight};
	UInt32 count = 2;
};

inline TickPlan PlanTick(StereoMode mode, UInt32 tick) {
	TickPlan plan;
	if (mode == StereoMode::Aer) {
		plan.count = 1;
		plan.eyes[0] = (tick & 1) == 0 ? openvr::kEyeLeft : openvr::kEyeRight;
		plan.eyes[1] = plan.eyes[0];
	}
	return plan;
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

// renderedThisTick: the eye was rendered and captured in this tick.
// hasPicture: its texture holds a picture from this or an earlier tick.
inline SubmitKind PlanSubmit(bool renderedThisTick, bool hasPicture) {
	if (renderedThisTick) {
		return SubmitKind::Fresh;
	}
	return hasPicture ? SubmitKind::WithPose : SubmitKind::Nothing;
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
