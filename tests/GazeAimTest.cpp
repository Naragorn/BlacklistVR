// Checks head-gaze aiming (vr/GazeAim.h): when the game is told that its
// camera looks where the head looks, what direction that is, and what
// becomes of the player's own look input.

#include <cstdio>
#include <cstdlib>

#include "vr/GazeAim.h"

namespace {

using namespace blvr;
using namespace blvr::vr;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

constexpr float kDegrees = 3.14159265358979f / 180.0f;

bool Near(SInt32 a, SInt32 b, SInt32 within = 2) { return std::abs(a - b) <= within; }

void TestWhen() {
	std::printf("When the gaze aims\n");
	GazeState state;
	state.wanted = true;
	state.reference = true;
	state.headPose = true;
	state.playersCamera = true;
	Check(GazeAims(state), "wanted, a reference, a head pose, the player's own camera: it aims");
	GazeState off = state;
	off.wanted = false;
	Check(!GazeAims(off), "[VR] HeadAim=0: the game's camera aims");
	off = state;
	off.reference = false;
	Check(!GazeAims(off), "no reference yet: straight ahead is not known");
	off = state;
	off.headPose = false;
	Check(!GazeAims(off), "no head pose: nothing to aim with");
	off = state;
	off.playersCamera = false;
	Check(!GazeAims(off), "no camera of the player's own: a menu, a loading screen");
	off = state;
	off.cinematic = true;
	Check(!GazeAims(off), "a film or a scripted shot: the camera is the game's");
}

void TestWhyNot() {
	std::printf("Why the gaze does not aim\n");
	GazeState state;
	Check(WhyNot(state) == GazeRefusal::Off, "nothing given: it is switched off first of all");
	state.wanted = true;
	Check(WhyNot(state) == GazeRefusal::NoCamera, "wanted, no camera of the player's own");
	state.playersCamera = true;
	state.cinematic = true;
	Check(WhyNot(state) == GazeRefusal::Cinematic, "a camera, but the game directs it");
	state.cinematic = false;
	state.onScreen = true;
	Check(WhyNot(state) == GazeRefusal::OnScreen, "a menu on the screen in the room: nothing to aim at");
	state.onScreen = false;
	Check(WhyNot(state) == GazeRefusal::NoReference, "the player's camera, no reference yet");
	state.reference = true;
	Check(WhyNot(state) == GazeRefusal::NoHeadPose, "a reference, no head pose");
	state.headPose = true;
	Check(WhyNot(state) == GazeRefusal::None && GazeAims(state), "everything there: it aims");
	const GazeRefusal all[7] = {GazeRefusal::None, GazeRefusal::Off, GazeRefusal::NoCamera, GazeRefusal::Cinematic,
	                            GazeRefusal::OnScreen, GazeRefusal::NoReference, GazeRefusal::NoHeadPose};
	bool named = true;
	for (const GazeRefusal refusal : all) {
		named = named && RefusalText(refusal) != nullptr && RefusalText(refusal)[0] != '\0';
	}
	Check(named, "every answer has words for the log");
}

void TestPictureBase() {
	std::printf("What the picture stands on\n");
	const game::Rotator gaze = {3641, -5668, 0};
	const game::Rotator own = {-201, -207, 0};
	Check(PictureStandsOnOwnHeading(true, gaze, gaze), "handed the gaze that was put into the actor: the camera's own heading");
	Check(!PictureStandsOnOwnHeading(true, own, gaze), "handed something else - another actor, a new level: what was handed in");
	Check(!PictureStandsOnOwnHeading(false, gaze, gaze), "no gaze was put anywhere: what was handed in");
	const game::Rotator rolled = {3641, -5668, 7};
	Check(!PictureStandsOnOwnHeading(true, rolled, gaze), "a rotation that differs in its roll alone is not the gaze");
}

void TestWhoIsTold() {
	std::printf("Who is told the gaze\n");
	const void* camera = &g_failures;
	const void* other = &camera;
	Check(GazeAnswers(true, 0, camera, camera, 7, 7), "the gaze aims, the player's camera, the game's thread: the gaze");
	Check(!GazeAnswers(false, 0, camera, camera, 7, 7), "the gaze does not aim: the camera's own direction");
	Check(!GazeAnswers(true, 1, camera, camera, 7, 7), "asked for the way to walk: the camera's own direction");
	Check(!GazeAnswers(true, 2, camera, camera, 7, 7), "and so inside a second such question");
	Check(!GazeAnswers(true, 0, other, camera, 7, 7), "another camera: its own direction");
	Check(!GazeAnswers(true, 0, camera, camera, 8, 7), "another thread: the camera's own direction");
	Check(!GazeAnswers(true, 0, nullptr, nullptr, 7, 7), "no camera at all: nothing to tell");
}

void TestDirection() {
	std::printf("Where the gaze looks\n");
	const game::Rotator camera = {1200, -207, 35};  // the game's own pitch, heading and roll
	game::Rotator gaze = GazeRotation(camera, Pose{});
	Check(gaze.yaw == -207, "the head straight ahead: the camera's heading");
	Check(gaze.pitch == 0, "and level - the camera's own pitch is not the gaze's");
	Check(gaze.roll == 35, "the camera's roll stays the camera's");

	gaze = GazeRotation(camera, YawPose(30.0f * kDegrees));  // to the left
	Check(Near(gaze.yaw, -207 - 5461) && gaze.pitch == 0, "30 degrees to the left: 5461 units less heading");
	gaze = GazeRotation(camera, PitchPose(20.0f * kDegrees));
	Check(Near(gaze.pitch, 3641) && Near(gaze.yaw, -207), "20 degrees up: 3641 units of pitch, the heading as it was");
	gaze = GazeRotation(camera, Compose(YawPose(-40.0f * kDegrees), PitchPose(-15.0f * kDegrees)));
	Check(Near(gaze.yaw, -207 + 7282) && Near(gaze.pitch, -2731), "40 degrees to the right and 15 down");
	gaze = GazeRotation(camera, RollPose(25.0f * kDegrees));
	Check(Near(gaze.yaw, -207) && gaze.pitch == 0 && gaze.roll == 35, "a tilted head aims where an upright one does");

	// The heading is the camera's own number plus the head's turn: no jump
	// where the camera's heading has gone round more than once.
	const game::Rotator far = {0, 70000, 0};
	gaze = GazeRotation(far, YawPose(-90.0f * kDegrees));
	Check(Near(gaze.yaw, 70000 + 16384), "a heading beyond a full turn keeps its count");
	const game::Rotator behind = {0, 32000, 0};
	gaze = GazeRotation(behind, YawPose(-10.0f * kDegrees));
	Check(Near(gaze.yaw, 32000 + 1820), "across the half turn: on, not round the other way");

	Pose leaning;
	leaning.position = {0.3f, -0.1f, 0.2f};
	gaze = GazeRotation(camera, leaning);
	Check(gaze.yaw == -207 && gaze.pitch == 0, "leaning moves the eye, not the direction");
}

void TestAimTrace() {
	std::printf("The camera's aim trace of a tick\n");
	const void* camera = &g_failures;
	const void* other = &camera;
	Check(TraceGetsGaze(true, camera, camera, 7, 7), "the gaze aims, the player's camera, the game's thread: by the gaze");
	Check(!TraceGetsGaze(false, camera, camera, 7, 7), "the gaze does not aim: by the camera");
	Check(!TraceGetsGaze(true, other, camera, 7, 7), "another camera: by its own aim");
	Check(!TraceGetsGaze(true, camera, camera, 8, 7), "another thread: left alone");
	Check(!TraceGetsGaze(true, nullptr, nullptr, 7, 7), "no camera: nothing");

	const game::Rotator put = {-3641, 13012, 0};
	Check(AimHoldsGaze(true, put, put), "the aim rotation is the gaze that was put there: it holds the gaze");
	Check(!AimHoldsGaze(false, put, put), "nothing was put: it is the camera's own, whatever it says");
	Check(!AimHoldsGaze(true, {-3641, 13013, 0}, put), "another heading: the tick has worked the camera's own out again");
	Check(!AimHoldsGaze(true, {-3640, 13012, 0}, put) && !AimHoldsGaze(true, {-3641, 13012, 1}, put),
	      "another pitch, another roll: the camera's own as well");

	std::printf("Where a point lies from another\n");
	const game::Vector from = {100.0f, 200.0f, 50.0f};
	game::Rotator to = DirectionTo(from, {1100.0f, 200.0f, 50.0f});
	Check(to.yaw == 0 && to.pitch == 0 && to.roll == 0, "straight along X: heading 0, level");
	to = DirectionTo(from, {100.0f, 1200.0f, 50.0f});
	Check(Near(to.yaw, 16384) && to.pitch == 0, "along Y: a quarter turn to the right");
	to = DirectionTo(from, {-900.0f, 200.0f, 50.0f});
	Check(Near(to.yaw, 32768) || Near(to.yaw, -32768), "behind: half a turn");
	to = DirectionTo(from, {1100.0f, 200.0f, 1050.0f});
	Check(to.yaw == 0 && Near(to.pitch, 8192), "as far up as ahead: 45 degrees up");
	to = DirectionTo(from, {1100.0f, 1200.0f, 50.0f - 1414.2136f});
	Check(Near(to.yaw, 8192) && Near(to.pitch, -8192), "to the right and down");
	to = DirectionTo(from, {100.0f, 200.0f, 950.0f});
	Check(to.yaw == 0 && Near(to.pitch, 16384), "straight up: no heading, a quarter turn of pitch");
	to = DirectionTo(from, from);
	Check(to.yaw == 0 && to.pitch == 0 && to.roll == 0, "the same point: no direction");
}

void TestReticle() {
	std::printf("The reticle's place in the interface\n");
	// The camera keeps the reticle as a fraction of the viewport and in its
	// pixels: 0.5 and 0.4 of a 4326x3368 viewport.
	const game::Vector fraction = {0.5f, 0.4f, 0.0f};
	const game::Vector pixels = {2163.0f, 1347.2f, 0.0f};
	game::Vector place = pixels;
	Check(ReticleToMiddle(place, fraction, pixels), "the camera's own reticle place: moved");
	Check(Near(static_cast<SInt32>(place.x), 2163) && Near(static_cast<SInt32>(place.y), 1684),
	      "to the viewport's middle - where the head looks");
	Check(place.z == 0.0f, "its third number stays");

	place = {1000.0f, 500.0f, 0.0f};
	Check(!ReticleToMiddle(place, fraction, pixels) && place.x == 1000.0f && place.y == 500.0f,
	      "another place than the camera keeps (the game's other way to it): left alone");
	place = pixels;
	Check(!ReticleToMiddle(place, {0.0f, 0.4f, 0.0f}, pixels) && place.x == pixels.x,
	      "no fraction across: the viewport's size is not known, left alone");
	place = pixels;
	Check(!ReticleToMiddle(place, {0.5f, 0.0f, 0.0f}, pixels) && place.y == pixels.y, "nor without a fraction down");

	// The stage stands in the room: the reticle goes where the head looks on it.
	place = pixels;
	Check(ReticleTo(place, fraction, pixels, 0.25f, 0.75f) && Near(static_cast<SInt32>(place.x), 1081) &&
	          Near(static_cast<SInt32>(place.y), 2526),
	      "a quarter across and three quarters down the stage: that place of the viewport");
	place = pixels;
	Check(ReticleTo(place, fraction, pixels, -0.5f, 1.5f) && place.x < 0.0f && place.y > 3368.0f,
	      "past the stage's edge: told as it is - outside what the interface draws");
	place = {1000.0f, 500.0f, 0.0f};
	Check(!ReticleTo(place, fraction, pixels, 0.25f, 0.75f) && place.x == 1000.0f, "another place than the camera keeps: left alone");
	place = pixels;
	Check(!ReticleTo(place, {0.0f, 0.4f, 0.0f}, pixels, 0.25f, 0.75f) && place.x == pixels.x, "no fraction: left alone");
}

void TestLookInput() {
	std::printf("The player's look input while the gaze aims\n");
	const void* camera = &g_failures;
	const void* other = &camera;
	LookInput look = {120.0f, -45.0f};
	Check(HeadOwnsPitch(true, false, camera, camera),
	      "the gaze aims, the player's camera, the camera held level: up and down is taken out");
	Check(!HeadOwnsPitch(true, true, camera, camera),
	      "the camera may rise and sink: up and down stays, and moves the camera round the player");
	Check(!HeadOwnsPitch(false, false, camera, camera), "the gaze does not aim: the look input is the game's");
	Check(!HeadOwnsPitch(false, true, camera, camera), "and so it is with a camera that may rise");
	Check(!HeadOwnsPitch(true, false, other, camera), "another camera: its look input is its own");
	Check(!HeadOwnsPitch(true, false, nullptr, nullptr), "no camera: nothing to hold");
	look = WithoutPitch(look);
	Check(look.sideways == 120.0f && look.upDown == 0.0f, "sideways stays - it turns the camera round the player - up and down goes");
}

}  // namespace

int main() {
	TestWhen();
	TestWhyNot();
	TestPictureBase();
	TestWhoIsTold();
	TestDirection();
	TestAimTrace();
	TestReticle();
	TestLookInput();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
