// Checks how a tick becomes eye pictures in the two stereo modes (vr/StereoPlan.h).

#include <cstdio>
#include <cstring>

#include "vr/StereoPlan.h"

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

using namespace blvr::vr;
constexpr int kLeft = blvr::vr::openvr::kEyeLeft;
constexpr int kRight = blvr::vr::openvr::kEyeRight;

void TestTicks() {
	std::printf("Ticks\n");
	for (UInt32 tick = 0; tick < 3; ++tick) {
		TickPlan plan = PlanTick(StereoMode::Stereo, tick, 0, true);
		Check(plan.count == 2 && plan.views[0] == kLeft && plan.views[1] == kRight,
		      "stereo, pictures of the view submitted: both eyes every tick, the left first");
		plan = PlanTick(StereoMode::Stereo, tick, 1, true);
		Check(plan.count == 3 && plan.views[0] == kLeft && plan.views[1] == kRight && plan.views[2] == kViewFlush,
		      "stereo, pictures a view behind: and a view that brings the right eye's picture out");
	}
	const UInt32 both[2] = {0, 1};
	for (const UInt32 behind : both) {
		TickPlan plan = PlanTick(StereoMode::Aer, 0, behind, true);
		Check(plan.count == 1 && plan.views[0] == kLeft, "AER: the left eye on even ticks");
		plan = PlanTick(StereoMode::Aer, 1, behind, true);
		Check(plan.count == 1 && plan.views[0] == kRight, "AER: the right eye on odd ticks");
		plan = PlanTick(StereoMode::Aer, 0xFFFFFFFE, behind, true);
		Check(plan.count == 1 && plan.views[0] == kLeft, "AER: the turn survives a large tick count");
	}
}

// Which eye's picture a render presents: the view it submits, or - with the
// game's antialiasing that shows a frame late - the view of the render before.
void TestScreen() {
	std::printf("A screen in the room\n");
	const TickPlan plan = PlanScreen();
	Check(plan.count == 1 && plan.views[0] == kViewScreen, "one render a tick: the game's own view of its frame");
	Check(kViewScreen != kLeft && kViewScreen != kRight && kViewScreen != kViewFlush && kViewScreen != kNoEye,
	      "a view of its own - no eye's, not the flush");
	Check(ShownEye(kViewScreen, kLeft, 0) == kNoEye && ShownEye(kViewScreen, kViewScreen, 1) == kNoEye,
	      "its picture is no eye's, whatever the antialiasing");
	Check(ShownEye(kLeft, kViewScreen, 1) == kNoEye, "nor is the first picture after it, a view behind");
}

// The first world tick after a screen in the room, a film or a loading
// screen: the eye AER would not render holds a picture from before.
void TestAfterCover() {
	std::printf("The first world tick after a screen, a film or a loading screen\n");
	for (UInt32 tick = 0; tick < 2; ++tick) {
		TickPlan plan = PlanTick(StereoMode::Aer, tick, 0, false);
		Check(plan.count == 2 && plan.views[0] == kLeft && plan.views[1] == kRight,
		      "AER, the eyes' pictures from before the world came back: both eyes, the left first, on either turn");
		plan = PlanTick(StereoMode::Aer, tick, 1, false);
		Check(plan.count == 3 && plan.views[0] == kLeft && plan.views[1] == kRight && plan.views[2] == kViewFlush,
		      "and a view behind: both eyes and the flush that brings the right eye's picture out");
	}
	const TickPlan plan = PlanTick(StereoMode::Aer, 7, 1, false);
	const int shown[3] = {ShownEye(plan.views[0], kViewScreen, 1), ShownEye(plan.views[1], plan.views[0], 1),
	                      ShownEye(plan.views[2], plan.views[1], 1)};
	Check(shown[0] == kNoEye && shown[1] == kLeft && shown[2] == kRight,
	      "a view behind, after the screen: nothing worth keeping, then both eyes, each of this tick");
	bool same = true;
	for (UInt32 behind = 0; behind < 2; ++behind) {
		const TickPlan current = PlanTick(StereoMode::Stereo, 3, behind, true);
		const TickPlan stale = PlanTick(StereoMode::Stereo, 3, behind, false);
		same = same && current.count == stale.count && current.views[0] == stale.views[0] &&
		       current.views[1] == stale.views[1] && current.views[2] == stale.views[2];
	}
	Check(same, "stereo renders both eyes every tick either way");
	Check(PlanTick(StereoMode::Aer, 1, 0, true).count == 1 && PlanTick(StereoMode::Aer, 1, 0, true).views[0] == kRight,
	      "AER with both eyes' pictures of this stretch: one eye a tick again, by its turn");
}

void TestShown() {
	std::printf("The picture a render presents\n");
	Check(ShownEye(kLeft, kRight, 0) == kLeft && ShownEye(kRight, kLeft, 0) == kRight, "at once: the eye whose view it submits");
	Check(ShownEye(kViewFlush, kRight, 0) == kNoEye, "at once: a flush shows no eye's picture");
	Check(ShownEye(kRight, kLeft, 1) == kLeft && ShownEye(kViewFlush, kRight, 1) == kRight, "a view behind: the eye of the render before");
	Check(ShownEye(kLeft, kViewFlush, 1) == kNoEye && ShownEye(kLeft, kNoEye, 1) == kNoEye,
	      "a view behind: after the flush, or after nothing, no eye's picture");

	// A stereo tick a view behind: which eye's picture each of its three
	// renders presents, from the last view of the tick before on.
	int previous = kNoEye;
	for (int tick = 0; tick < 2; ++tick) {
		const TickPlan plan = PlanTick(StereoMode::Stereo, static_cast<UInt32>(tick), 1, true);
		const int shown[3] = {ShownEye(plan.views[0], previous, 1), ShownEye(plan.views[1], plan.views[0], 1),
		                      ShownEye(plan.views[2], plan.views[1], 1)};
		Check(shown[0] == kNoEye && shown[1] == kLeft && shown[2] == kRight,
		      "a view behind: nothing worth keeping, then the left eye, then the right - both of this tick");
		previous = plan.views[2];
	}
	// AER a view behind: every render presents the eye of the tick before.
	previous = kNoEye;
	const int expected[4] = {kNoEye, kLeft, kRight, kLeft};
	bool turns = true;
	for (UInt32 tick = 0; tick < 4; ++tick) {
		const TickPlan plan = PlanTick(StereoMode::Aer, tick, 1, true);
		turns = turns && ShownEye(plan.views[0], previous, 1) == expected[tick];
		previous = plan.views[0];
	}
	Check(turns, "AER a view behind: each tick presents the eye submitted the tick before");
}

// Which of the game's antialiasing settings show a frame late.
void TestViewsBehind() {
	std::printf("Views behind, by the game's antialiasing\n");
	bool atOnce = true;
	const SInt32 direct[7] = {-1, 0, 1, 2, 3, 6, 7};
	for (const SInt32 setting : direct) {
		atOnce = atOnce && ViewsBehind(setting) == 0;
	}
	Check(atOnce, "0 to 3, 6, 7, and none known: the picture is the view submitted");
	Check(ViewsBehind(4) == 1 && ViewsBehind(5) == 1, "4 and 5: a view behind");
}

void TestFlush() {
	std::printf("The flush's view\n");
	Check(FlushFarPlane(2.0f) == 3.0f, "it sees half as far again as its near plane");
	Check(FlushFarPlane(0.0f) > 0.01f && FlushFarPlane(-5.0f) > 0.01f, "a near plane that is none still gives a frustum with depth");
}

void TestMonitor() {
	std::printf("Monitor\n");
	Check(GoesToMonitor(kLeft) && !GoesToMonitor(kRight), "the monitor shows the left eye only");
	Check(!GoesToMonitor(kNoEye), "a render that presents no eye's picture shows nothing");
}

void TestSubmit() {
	std::printf("Submit\n");
	Check(PlanSubmit(true, true) == SubmitKind::Fresh, "a picture of this tick's pose: fresh");
	Check(PlanSubmit(false, true) == SubmitKind::WithPose, "a picture of an older pose goes with that pose");
	Check(PlanSubmit(false, false) == SubmitKind::Nothing && PlanSubmit(true, false) == SubmitKind::Nothing,
	      "no picture yet: nothing to submit");
}

// What an eye is handed at the end of a world tick: the log of the first
// world ticks after a screen, a film or a loading screen says it.
void TestEyePicture() {
	std::printf("What an eye is handed\n");
	Check(WhatEyeGets(false, false, false) == EyePicture::None && WhatEyeGets(false, true, true) == EyePicture::None,
	      "no picture in its texture: none, whatever else");
	Check(WhatEyeGets(true, true, true) == EyePicture::RenderedNow, "rendered in this tick");
	Check(WhatEyeGets(true, false, true) == EyePicture::OfThisStretch,
	      "an older one, rendered since the world came back - the eye AER does not render");
	Check(WhatEyeGets(true, false, false) == EyePicture::FromBefore && WhatEyeGets(true, true, false) == EyePicture::FromBefore,
	      "one from before the world came back: a film's, a loading screen's, the world's before them");
	const EyePicture all[4] = {EyePicture::None, EyePicture::RenderedNow, EyePicture::OfThisStretch, EyePicture::FromBefore};
	bool named = true;
	for (int i = 0; i < 4; ++i) {
		named = named && EyePictureName(all[i]) != nullptr && EyePictureName(all[i])[0] != 0;
		for (int j = 0; j < i; ++j) {
			named = named && std::strcmp(EyePictureName(all[i]), EyePictureName(all[j])) != 0;
		}
	}
	Check(named, "each has a name of its own for the log");
}

void TestNames() {
	std::printf("Names\n");
	bool known = false;
	Check(StereoModeByName("stereo", &known) == StereoMode::Stereo && known, "stereo");
	Check(StereoModeByName("AER", &known) == StereoMode::Aer && known, "AER in capitals");
	Check(StereoModeByName("Aer", &known) == StereoMode::Aer && known, "Aer in mixed case");
	Check(StereoModeByName("mono", &known) == StereoMode::Stereo && !known, "an unknown name is the default, and said to be unknown");
	Check(StereoModeByName("", &known) == StereoMode::Stereo && !known, "an empty name");
	Check(StereoModeByName(nullptr, &known) == StereoMode::Stereo && !known, "no name");
	Check(StereoModeByName("aerx", &known) == StereoMode::Stereo && !known, "a longer word is not AER");
	Check(StereoModeName(StereoMode::Aer)[0] == 'A' && StereoModeName(StereoMode::Stereo)[0] == 'S', "each mode has its name");
}

}  // namespace

int main() {
	TestTicks();
	TestShown();
	TestViewsBehind();
	TestFlush();
	TestMonitor();
	TestScreen();
	TestAfterCover();
	TestSubmit();
	TestEyePicture();
	TestNames();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
