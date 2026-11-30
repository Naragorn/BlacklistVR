#pragma once

#include "core/Types.h"
#include "vr/OpenVRTypes.h"

namespace blvr::vr {

// How a game tick becomes pictures for the two eyes.
//
// A tick is a row of renders, each submitting a view of the world. Which
// view the picture a render presents shows depends on the game's
// antialiasing (ViewsBehind below):
//   - the view the render submits; or
//   - "a view behind": the view of the render BEFORE it, whichever tick that
//     was in. Measured 2026-11-27 with antialiasing 5 (run win-eye-mark: the
//     left eye's camera alone lifted, and the lift shows in the picture
//     presented while the right eye's view is submitted). A render with no
//     view in it moves nothing along. The interface is drawn at once either
//     way.
//
// Stereo (the default): the left eye's view and the right eye's every tick.
// A view behind, a third render follows: a flush, a view of nothing,
// submitted only to bring the right eye's picture out in the same tick - the
// first render then presents the flush of the tick before, which nobody is
// shown. Either way both eyes' pictures are of this tick's world and this
// tick's head pose.
//
// AER (alternate eye rendering): one render a tick, the eyes taking turns.
// The eye that is not presented keeps its older picture, and every picture
// goes to the compositor with the head pose its view was submitted with, so
// it is turned to where the head is now. Half the rendering work or less, at
// the price of pictures a tick or two old - things that move look doubled.
//
// Pure decisions; tests/StereoPlanTest.cpp.
enum class StereoMode : UInt8 { Stereo, Aer };

// What a render submits: an eye's view (openvr::kEyeLeft, kEyeRight) or the
// flush. kNoEye: no eye's.
constexpr int kViewFlush = 2;
constexpr int kNoEye = -1;

// A screen in the room (vr/FlatScreen.h): while a menu covers the game a tick
// is one render of the game's own view of its frame, as on a monitor. Its
// picture goes to the screen; it is no eye's.
constexpr int kViewScreen = 3;

// How many renders late the picture of a view is presented, by the game's
// antialiasing (videoSettings.ini, AntialiasingStrategy; the session's is
// [VR] Antialiasing). Measured 2026-11-27 with the left eye's camera lifted
// and each picture taken as the view its render submitted, one run a setting
// (runs win-behind-aa<n>-ao0, tools/win/disparity.ps1 -Vertical): with 0, 1,
// 2, 3, 6 and 7 the lift is in the left picture, with 4 and 5 in the right.
// The game's ambient occlusion changes nothing (win-behind-aa1-ao23).
inline UInt32 ViewsBehind(SInt32 antialiasing) { return antialiasing == 4 || antialiasing == 5 ? 1u : 0u; }

struct TickPlan {
	int views[3] = {openvr::kEyeLeft, openvr::kEyeRight, kViewFlush};
	UInt32 count = 2;
};

// behind: how many renders late a view's picture is presented (0 or 1).
// eyesCurrent: both eyes hold a picture rendered since the world last came
// back (EyePicture below). Without it AER would hand the eye it does not
// render a picture from before - the film's last frame, the world before
// a loading screen, for a tick in one eye - or none at the session's
// start (docs/architecture.md, state-change audit, finding 1). Such a tick
// renders both eyes, as Stereo does.
inline TickPlan PlanTick(StereoMode mode, UInt32 tick, UInt32 behind, bool eyesCurrent) {
	TickPlan plan;
	if (mode == StereoMode::Aer && eyesCurrent) {
		plan.count = 1;
		plan.views[0] = (tick & 1) == 0 ? openvr::kEyeLeft : openvr::kEyeRight;
		plan.views[1] = plan.views[2] = plan.views[0];
	} else if (behind != 0) {
		plan.count = 3;
	}
	return plan;
}

// The tick while the screen in the room is shown.
inline TickPlan PlanScreen() {
	TickPlan plan;
	plan.count = 1;
	plan.views[0] = plan.views[1] = plan.views[2] = kViewScreen;
	return plan;
}

// Which eye's picture a render presents: the eye whose view it submits, or -
// a view behind - the eye of the view the render before it submitted. None
// for the flush's own picture, after the flush, and at the very start.
inline int ShownEye(int view, int previousView, UInt32 behind) {
	const int shown = behind != 0 ? previousView : view;
	return shown == openvr::kEyeLeft || shown == openvr::kEyeRight ? shown : kNoEye;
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
// steady view for whoever watches, in either mode. (Leaving the monitor
// without pictures saves nothing that could be measured: runs
// win-times-spans-0 and -1 of 2026-11-28.)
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

// What an eye is handed at the end of a world tick. A stretch of the world
// begins where the eyes get the world again after a screen in the room, a
// film or a loading screen (or at the session's start).
enum class EyePicture : UInt8 {
	None,           // its texture holds no picture yet
	RenderedNow,    // rendered in this tick
	OfThisStretch,  // an older one, rendered in this stretch
	FromBefore,     // one from before it: a film's, a loading screen's, the world's before them
};

// hasPicture: the eye's texture holds a picture. freshPose: rendered in
// this tick. ofThisStretch: rendered since the world last came back.
inline EyePicture WhatEyeGets(bool hasPicture, bool freshPose, bool ofThisStretch) {
	if (!hasPicture) {
		return EyePicture::None;
	}
	if (!ofThisStretch) {
		return EyePicture::FromBefore;
	}
	return freshPose ? EyePicture::RenderedNow : EyePicture::OfThisStretch;
}

inline const char* EyePictureName(EyePicture picture) {
	switch (picture) {
		case EyePicture::RenderedNow:
			return "a picture rendered now";
		case EyePicture::OfThisStretch:
			return "an older picture of this stretch";
		case EyePicture::FromBefore:
			return "a picture from before the world came back";
		default:
			return "no picture";
	}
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
