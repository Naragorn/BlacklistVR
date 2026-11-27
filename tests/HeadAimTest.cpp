// Checks head-gaze aiming's reckoning (vr/HeadAim.h): the body's heading from
// the player's turn, the camera's target from body and head.

#include <cstdio>

#include "vr/HeadAim.h"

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

void TestWrap() {
	std::printf("Wrap\n");
	Check(WrapUnits(0) == 0 && WrapUnits(100) == 100 && WrapUnits(-100) == -100, "small angles stay");
	Check(WrapUnits(32767) == 32767 && WrapUnits(32768) == -32768, "half a turn is the negative half");
	Check(WrapUnits(65536) == 0 && WrapUnits(65536 + 5) == 5 && WrapUnits(-65536 - 5) == -5, "whole turns drop out");
	Check(WrapUnits(40000) == 40000 - 65536, "past half a turn comes back the short way");
}

void TestStart() {
	std::printf("Start\n");
	HeadAim aim;
	Check(!aim.Started(), "not started at first");
	// The camera looks at 10000; the head is turned 2000 to the right of its
	// reference. The body is then at 8000, and the camera stays at 10000.
	AimTarget target = aim.Update(10000, 2000, 500);
	Check(aim.Started() && target.bodyYaw == 8000, "the body is the camera's heading less the head's");
	Check(target.cameraYaw == 10000, "the view does not jump at the start");
	Check(target.cameraPitch == 500, "the camera's pitch is the head's");
}

void TestHeadTurns() {
	std::printf("The head turns\n");
	HeadAim aim;
	aim.Update(10000, 0, 0);
	// The game left the heading as written; the head turns 3000 to the right.
	AimTarget target = aim.Update(10000, 3000, -1000);
	Check(target.bodyYaw == 10000 && target.cameraYaw == 13000 && target.cameraPitch == -1000, "the camera follows the head, the body stays");
	target = aim.Update(13000, -2000, 0);
	Check(target.bodyYaw == 10000 && target.cameraYaw == 8000, "and back the other way");
}

void TestPlayerTurns() {
	std::printf("The player turns\n");
	HeadAim aim;
	aim.Update(10000, 1000, 0);  // body 9000, camera written 10000
	// The mouse turned the camera 400 to the right since: it reads 10400.
	AimTarget target = aim.Update(10400, 1000, 0);
	Check(target.bodyYaw == 9400 && target.cameraYaw == 10400, "the game's own turn goes into the body");
	// Head and mouse in the same tick: head +500 more, mouse -300.
	target = aim.Update(10400 - 300, 1500, 0);
	Check(target.bodyYaw == 9100 && target.cameraYaw == 10600, "a turn and a head move in one tick");
	// The game changed nothing: nothing drifts.
	target = aim.Update(10600, 1500, 0);
	Check(target.bodyYaw == 9100 && target.cameraYaw == 10600, "no input: no drift");
}

void TestWrapAround() {
	std::printf("Around the turn\n");
	HeadAim aim;
	aim.Update(32000, 0, 0);
	// The head turns 2000 right: the target passes half a turn and wraps.
	AimTarget target = aim.Update(32000, 2000, 0);
	Check(target.cameraYaw == 34000 - 65536, "the camera's heading wraps past half a turn");
	// The game holds the heading unwrapped (34000); read back, the turn is 0.
	target = aim.Update(34000, 2000, 0);
	Check(target.bodyYaw == 32000 && target.cameraYaw == 34000 - 65536, "a heading the game keeps unwrapped is no turn");
	// A turn across the wrap: written -31536, read -31536 - 3000 as 31000.
	target = aim.Update(31000, 2000, 0);
	Check(target.bodyYaw == 29000, "a turn across the wrap is the short way round");
}

void TestPitchAndRestart() {
	std::printf("Pitch limit and restart\n");
	HeadAim aim;
	AimTarget target = aim.Update(0, 0, 16384);
	Check(target.cameraPitch == HeadAim::kPitchLimit, "looking straight up is held at the limit");
	target = aim.Update(0, 0, -16384);
	Check(target.cameraPitch == -HeadAim::kPitchLimit, "and straight down");
	target = aim.Update(0, 0, HeadAim::kPitchLimit);
	Check(target.cameraPitch == HeadAim::kPitchLimit, "the limit itself passes");

	// A recenter: the head's angle against its new reference is 0, the camera
	// stays where it is and the body takes its heading.
	aim.Update(5000, 4000, 0);
	aim.Restart();
	Check(!aim.Started(), "restarted");
	target = aim.Update(5000, 0, 0);
	Check(target.bodyYaw == 5000 && target.cameraYaw == 5000, "after a restart the body is the camera's heading");
}

}  // namespace

int main() {
	TestWrap();
	TestStart();
	TestHeadTurns();
	TestPlayerTurns();
	TestWrapAround();
	TestPitchAndRestart();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
