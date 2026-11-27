// Checks head-gaze aiming's reckoning (vr/HeadAim.h): the game's camera steered
// to the body's heading plus the head's direction through look input, against
// a game that answers that input with a gain the reckoning does not know.

#include <cmath>
#include <cstdio>
#include <cstdlib>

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

using namespace blvr;
using namespace blvr::vr;

// The game as far as aiming meets it: look input turns its camera, so many
// units to one unit of input; a positive vertical input looks down.
struct Game {
	SInt32 yaw = 0;
	SInt32 pitch = 0;
	float gain = HeadAim::kFirstGain;
	void Take(const AimStep& step) {
		yaw = WrapUnits(yaw + static_cast<SInt32>(std::lround(gain * step.lookX)));
		pitch -= static_cast<SInt32>(std::lround(gain * step.lookY));
	}
};

// Runs the loop with a still player; returns the last step.
AimStep Run(HeadAim& aim, Game& game, SInt32 headYaw, SInt32 headPitch, int ticks) {
	AimStep step;
	for (int i = 0; i < ticks; ++i) {
		step = aim.Update(game.yaw, game.pitch, headYaw, headPitch, 0.0f);
		game.Take(step);
	}
	return step;
}

bool Near(SInt32 a, SInt32 b, SInt32 within) { return std::abs(WrapUnits(a - b)) <= within; }

void TestWrap() {
	std::printf("Wrap\n");
	Check(WrapUnits(0) == 0 && WrapUnits(100) == 100 && WrapUnits(-100) == -100, "small angles stay");
	Check(WrapUnits(32767) == 32767 && WrapUnits(32768) == -32768, "half a turn is the negative half");
	Check(WrapUnits(65536) == 0 && WrapUnits(65536 + 5) == 5 && WrapUnits(-65536 - 5) == -5, "whole turns drop out");
	Check(WrapUnits(40000) == 40000 - 65536, "past half a turn comes back the short way");
}

void TestLookEvents() {
	std::printf("The player's look events\n");
	Check(SortLookEvent(true, true, true, false) == LookEvent::TurnsBody, "steering: the horizontal axis turns the body");
	Check(SortLookEvent(true, true, false, true) == LookEvent::Dropped, "steering: the vertical axis is dropped");
	Check(SortLookEvent(true, true, false, false) == LookEvent::Pass, "steering: another axis passes");
	Check(SortLookEvent(true, false, true, false) == LookEvent::Pass, "steering: a key press on a look key's number passes");
	Check(SortLookEvent(false, true, true, false) == LookEvent::Pass && SortLookEvent(false, true, false, true) == LookEvent::Pass,
	      "not steering: everything passes");
}

void TestStart() {
	std::printf("Start\n");
	HeadAim aim;
	Check(!aim.Started(), "not started at first");
	// The camera looks at 10000; the head is turned 2000 to the right of its
	// reference. The body is then at 8000, and nothing has to turn.
	const AimStep step = aim.Update(10000, 0, 2000, 0, 0.0f);
	Check(aim.Started() && step.bodyYaw == 8000, "the body is the camera's heading less the head's");
	Check(step.lookX == 0.0f && step.lookY == 0.0f, "the view does not jump at the start");
}

void TestHeadTurns() {
	std::printf("The head turns\n");
	HeadAim aim;
	Game game;
	game.yaw = 10000;
	Run(aim, game, 0, 0, 1);
	AimStep step = Run(aim, game, 3000, 0, 1);
	Check(step.lookX > 0.0f, "a head turned to the right sends look input to the right");
	step = Run(aim, game, 3000, 0, 20);
	Check(Near(game.yaw, 13000, HeadAim::kCloseEnough), "the camera arrives where the head looks");
	Check(step.bodyYaw == 10000, "the body has stayed");
	Check(step.lookX == 0.0f, "and once there nothing more is sent");
	Run(aim, game, -2000, 0, 20);
	Check(Near(game.yaw, 8000, HeadAim::kCloseEnough), "and back the other way");
}

void TestPitch() {
	std::printf("Looking up and down\n");
	HeadAim aim;
	Game game;
	AimStep step = Run(aim, game, 0, 0, 1);
	step = aim.Update(game.yaw, game.pitch, 0, 3000, 0.0f);
	Check(step.lookY < 0.0f, "a head looking up sends look input upwards (negative)");
	Run(aim, game, 0, 3000, 20);
	Check(Near(game.pitch, 3000, HeadAim::kCloseEnough), "the camera's pitch arrives at the head's");
	Run(aim, game, 0, 16384, 60);
	Check(Near(game.pitch, HeadAim::kPitchLimit, HeadAim::kCloseEnough), "straight up is held at the limit");
	Run(aim, game, 0, -16384, 80);
	Check(Near(game.pitch, -HeadAim::kPitchLimit, HeadAim::kCloseEnough), "and straight down");

	// The game moves the pitch by itself (the player's own input never gets
	// that far - a recoil, say): it is brought back to the head's.
	Run(aim, game, 0, 0, 80);
	game.pitch = -2500;
	Run(aim, game, 0, 0, 30);
	Check(Near(game.pitch, 0, HeadAim::kCloseEnough), "a pitch that is not the head's is brought back");
}

void TestUnknownGain() {
	std::printf("A game that answers otherwise than expected\n");
	const float gains[2] = {8.0f, 60.0f};
	for (const float gain : gains) {
		HeadAim aim;
		Game game;
		game.gain = gain;
		Run(aim, game, 0, 0, 1);
		// Never past the target by much, whatever the gain.
		SInt32 furthest = 0;
		for (int i = 0; i < 40; ++i) {
			game.Take(aim.Update(game.yaw, game.pitch, 5000, -2000, 0.0f));
			furthest = game.yaw > furthest ? game.yaw : furthest;
		}
		Check(Near(game.yaw, 5000, HeadAim::kCloseEnough) && Near(game.pitch, -2000, HeadAim::kCloseEnough),
		      gain < HeadAim::kFirstGain ? "a weaker answer: arrives" : "a stronger answer: arrives");
		Check(furthest < 5000 + 1500, gain < HeadAim::kFirstGain ? "a weaker answer: no overshoot" : "a stronger answer: little overshoot");
		Check(std::fabs(aim.GainX() - gain) < gain * 0.25f, "the gain has been learnt from the answers");
	}
}

void TestPlayerTurns() {
	std::printf("The player turns\n");
	HeadAim aim;
	Game game;
	game.yaw = 10000;
	Run(aim, game, 1000, 0, 1);  // body 9000
	// Ten units of mouse to the right: the body turns by what the game would
	// have turned, and the camera goes with it.
	AimStep step = aim.Update(game.yaw, game.pitch, 1000, 0, 10.0f);
	const SInt32 turned = static_cast<SInt32>(std::lround(10.0f * HeadAim::kFirstGain));
	Check(step.bodyYaw == 9000 + turned, "the mouse turns the body, with the game's own gain");
	game.Take(step);
	Run(aim, game, 1000, 0, 20);
	Check(Near(game.yaw, 10000 + turned, HeadAim::kCloseEnough), "and the camera follows the body");
	step = Run(aim, game, 1000, 0, 50);
	Check(step.bodyYaw == 9000 + turned, "no input: no drift");
}

void TestGameTurnsByItself() {
	std::printf("The game turns the camera itself\n");
	HeadAim aim;
	Game game;
	Run(aim, game, 2000, 0, 30);
	const SInt32 body = Run(aim, game, 2000, 0, 1).bodyYaw;
	// With the head still and nothing sent, the camera turns 600 (a stick, a
	// scripted turn): the body goes with it instead of pulling it back.
	game.yaw = WrapUnits(game.yaw + 600);
	AimStep step = aim.Update(game.yaw, game.pitch, 2000, 0, 0.0f);
	Check(step.bodyYaw == body + 600 && step.lookX == 0.0f, "a turn of the game's own goes into the body");
	// The camera's sway is no turn.
	game.yaw = WrapUnits(game.yaw + HeadAim::kOwnTurn - 1);
	step = aim.Update(game.yaw, game.pitch, 2000, 0, 0.0f);
	Check(step.bodyYaw == body + 600, "a move below the threshold is not the body's");
}

void TestWrapAround() {
	std::printf("Around the turn\n");
	HeadAim aim;
	Game game;
	game.yaw = 32000;
	Run(aim, game, 0, 0, 1);
	const AimStep step = Run(aim, game, 2000, 0, 30);
	Check(Near(game.yaw, 34000 - 65536, HeadAim::kCloseEnough), "the camera passes half a turn the short way");
	Check(step.bodyYaw == 32000, "and the body has not moved");
}

void TestLimitsAndRestart() {
	std::printf("Input limit and restart\n");
	HeadAim aim;
	Game game;
	Run(aim, game, 0, 0, 1);
	const AimStep far = aim.Update(game.yaw, game.pitch, 30000, 14000, 0.0f);
	Check(std::fabs(far.lookX) <= HeadAim::kMostInput && std::fabs(far.lookY) <= HeadAim::kMostInput,
	      "a far target is approached with a limited input a tick");

	aim.Restart();
	Check(!aim.Started(), "restarted");
	const AimStep again = aim.Update(5000, 0, 0, 0, 0.0f);
	Check(again.bodyYaw == 5000 && again.lookX == 0.0f, "after a restart the body is the camera's heading");
}

}  // namespace

int main() {
	TestWrap();
	TestLookEvents();
	TestStart();
	TestHeadTurns();
	TestPitch();
	TestUnknownGain();
	TestPlayerTurns();
	TestGameTurnsByItself();
	TestWrapAround();
	TestLimitsAndRestart();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
