// The figure walked by the stick at once in first person (vr/DirectWalk.h).

#include <cmath>
#include <cstdio>

#include "vr/DirectWalk.h"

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

void When() {
	std::printf("When the stick walks the figure\n");
	Check(WalkDirectly(true, true, true, Move::Moving), "set, first person, the camera following, walking: yes");
	Check(!WalkDirectly(false, true, true, Move::Moving), "not set: the game's");
	Check(!WalkDirectly(true, false, true, Move::Moving), "third person: the game's");
	Check(!WalkDirectly(true, true, false, Move::Moving), "a shot the game directs: the game's");
	Check(!WalkDirectly(true, true, true, Move::Cover) && !WalkDirectly(true, true, true, Move::Climbing) &&
	          !WalkDirectly(true, true, true, Move::HandToHand) && !WalkDirectly(true, true, true, Move::None),
	      "in cover, climbing, hand to hand, state not known: the game's own moves");
}

void How() {
	std::printf("How fast and where\n");
	const game::Vector gameVelocity{30.0f, 10.0f, -5.0f};
	game::Vector v = DirectVelocity(gameVelocity, 0.0f, 1.0f, 1.0f, 250.0f);
	Check(Near(v.x, 0.0f) && Near(v.y, 250.0f), "the stick full along y: full speed along y at once");
	Check(Near(v.z, -5.0f), "up and down stay the game's: steps, falling");
	v = DirectVelocity(gameVelocity, 3.0f, 4.0f, 0.5f, 250.0f);
	Check(Near(v.x, 75.0f) && Near(v.y, 100.0f), "half the stick: half the speed, the way the game's direction says");
	v = DirectVelocity(gameVelocity, 0.6f, 0.8f, 1.7f, 250.0f);
	Check(Near(v.x, 150.0f) && Near(v.y, 200.0f), "more than the full stick: full speed");
	v = DirectVelocity(gameVelocity, 0.6f, 0.8f, 0.01f, 250.0f);
	Check(Near(v.x, 0.0f) && Near(v.y, 0.0f) && Near(v.z, -5.0f), "the stick let go: standing at once");
	v = DirectVelocity(gameVelocity, 0.0f, 0.0f, 1.0f, 250.0f);
	Check(Near(v.x, 0.0f) && Near(v.y, 0.0f), "no direction: standing");
}

void Facing() {
	std::printf("Where the figure faces\n");
	Check(YawOfForward(game::Vector{1, 0, 0}) == 0 && YawOfForward(game::Vector{0, 1, 0}) == 16384,
	      "along x: 0; along y: a quarter turn, the engine's way");
	Check(YawOfForward(game::Vector{-1, 0, 0}) == 32768 && YawOfForward(game::Vector{0, -1, 0}) == 49152, "behind, and to the left");
	Check(YawOfForward(game::Vector{2, 2, 9}) == 8192, "up and down do not count");
	SInt32 yaw = 0;
	Check(!FacingYaw(game::Vector{0, 0, 1}, yaw), "straight up: no way to face");
	Check(FacingYaw(game::Vector{0, 3, 0}, yaw) && yaw == 16384, "a way across: faced");
}

}  // namespace

int main() {
	When();
	How();
	Facing();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
