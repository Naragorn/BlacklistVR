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
		Check(plan.count == 2 && plan.eyes[0] == kLeft && plan.eyes[1] == kRight, "stereo: both eyes every tick, the left first");
	}
	TickPlan plan = PlanTick(StereoMode::Aer, 0);
	Check(plan.count == 1 && plan.eyes[0] == kLeft, "AER: the left eye on even ticks");
	plan = PlanTick(StereoMode::Aer, 1);
	Check(plan.count == 1 && plan.eyes[0] == kRight, "AER: the right eye on odd ticks");
	plan = PlanTick(StereoMode::Aer, 0xFFFFFFFE);
	Check(plan.count == 1 && plan.eyes[0] == kLeft, "AER: the turn survives a large tick count");
}

void TestMonitor() {
	std::printf("Monitor\n");
	Check(GoesToMonitor(kLeft) && !GoesToMonitor(kRight), "the monitor shows the left eye only");
}

void TestSubmit() {
	std::printf("Submit\n");
	Check(PlanSubmit(true, true) == SubmitKind::Fresh, "rendered this tick: fresh");
	Check(PlanSubmit(true, false) == SubmitKind::Fresh, "rendered this tick for the first time: fresh");
	Check(PlanSubmit(false, true) == SubmitKind::WithPose, "an older picture goes with its pose");
	Check(PlanSubmit(false, false) == SubmitKind::Nothing, "no picture yet: nothing to submit");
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
