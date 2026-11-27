// Checks how a tick becomes eye pictures in the two stereo modes (vr/StereoPlan.h).

#include <cstdio>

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
		const TickPlan plan = PlanTick(StereoMode::Stereo, tick);
		Check(plan.count == 3 && plan.views[0] == kLeft && plan.views[1] == kRight && plan.views[2] == kViewFlush,
		      "stereo: both eyes every tick, the left first, and a view that brings the right eye's picture out");
	}
	TickPlan plan = PlanTick(StereoMode::Aer, 0);
	Check(plan.count == 1 && plan.views[0] == kLeft, "AER: the left eye on even ticks");
	plan = PlanTick(StereoMode::Aer, 1);
	Check(plan.count == 1 && plan.views[0] == kRight, "AER: the right eye on odd ticks");
	plan = PlanTick(StereoMode::Aer, 0xFFFFFFFE);
	Check(plan.count == 1 && plan.views[0] == kLeft, "AER: the turn survives a large tick count");
}

// The engine draws a view one render after it was submitted: what a render
// presents is the view of the render before it.
void TestAViewBehind() {
	std::printf("A view behind\n");
	Check(ShownEye(kLeft) == kLeft && ShownEye(kRight) == kRight, "after an eye's view: that eye's picture");
	Check(ShownEye(kViewFlush) == kNoEye && ShownEye(kNoEye) == kNoEye, "after the flush, or after nothing: no eye's picture");

	// A stereo tick: which eye's picture each of its three renders presents,
	// from the last view of the tick before on.
	int previous = kNoEye;
	for (int tick = 0; tick < 2; ++tick) {
		const TickPlan plan = PlanTick(StereoMode::Stereo, static_cast<UInt32>(tick));
		const int shown[3] = {ShownEye(previous), ShownEye(plan.views[0]), ShownEye(plan.views[1])};
		Check(shown[0] == kNoEye && shown[1] == kLeft && shown[2] == kRight,
		      "stereo: nothing worth keeping, then the left eye, then the right - both of this tick");
		previous = plan.views[2];
	}
	// AER: every render presents the eye of the tick before.
	previous = kNoEye;
	const int expected[4] = {kNoEye, kLeft, kRight, kLeft};
	bool turns = true;
	for (UInt32 tick = 0; tick < 4; ++tick) {
		const TickPlan plan = PlanTick(StereoMode::Aer, tick);
		turns = turns && ShownEye(previous) == expected[tick];
		previous = plan.views[0];
	}
	Check(turns, "AER: each tick presents the eye submitted the tick before");
}

void TestFlush() {
	std::printf("The flush's view\n");
	Check(FlushFarPlane(2.0f) == 3.0f, "it sees half as far again as its near plane");
	Check(FlushFarPlane(0.0f) > 0.01f && FlushFarPlane(-5.0f) > 0.01f, "a near plane that is none still gives a frustum with depth");
}

void TestMonitor() {
	std::printf("Monitor\n");
	Check(GoesToMonitor(kLeft) && !GoesToMonitor(kRight), "the monitor shows the left eye only");
}

void TestSubmit() {
	std::printf("Submit\n");
	Check(PlanSubmit(true, true) == SubmitKind::Fresh, "a picture of this tick's pose: fresh");
	Check(PlanSubmit(false, true) == SubmitKind::WithPose, "a picture of an older pose goes with that pose");
	Check(PlanSubmit(false, false) == SubmitKind::Nothing && PlanSubmit(true, false) == SubmitKind::Nothing,
	      "no picture yet: nothing to submit");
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
	TestAViewBehind();
	TestFlush();
	TestMonitor();
	TestSubmit();
	TestNames();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
