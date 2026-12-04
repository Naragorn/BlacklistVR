// Checks where the eyes' views stand against the game's camera (vr/ViewBase.h).

#include <cmath>
#include <cstdio>

#include "vr/ViewBase.h"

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

bool Near(float a, float b, float within = 1e-2f) { return std::fabs(a - b) < within; }

}  // namespace

int main() {
	std::printf("Where the view stands\n");
	// The camera at (700, 2040, 160) looks along +x. The figure stands 3 m
	// ahead of it and 0.4 m to its left, at (1000, 2000, 100). A hundred
	// units to the metre.
	const game::Vector figure{1000.0f, 2000.0f, 100.0f};
	const game::Vector camera{700.0f, 2040.0f, 160.0f};
	CloserView closer;
	game::Vector base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(base.x == camera.x && base.y == camera.y && base.z == camera.z && !ViewIsCloser(closer),
	      "the game's own distance, nothing raised: the camera's place itself");

	closer.distance = 0.5f;
	base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(ViewIsCloser(closer) && Near(base.x, 850.0f), "half the distance: forward along the camera's heading, half as far behind the figure");
	Check(Near(base.y, 2040.0f), "as far beside the figure as the camera was - the view over the shoulder stays one");
	Check(base.z == camera.z, "as high as the camera was");

	// The same camera looking along +y: the figure is then 0.4 m BEHIND it and 3 m to its side.
	base = ViewBase(camera, 1.5707963f, figure, true, closer, 100.0f);
	Check(Near(base.x, camera.x) && Near(base.y, camera.y), "a figure the camera does not stand behind: no step forward");
	// Looking 45 degrees between: the figure is 1.84 m ahead along that heading.
	base = ViewBase(camera, 0.7853982f, figure, true, closer, 100.0f);
	Check(Near(base.x, 765.0f) && Near(base.y, 2105.0f), "another heading: forward along that one, by half of how far ahead the figure is");

	closer.raise = -0.25f;
	base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(Near(base.z, 135.0f) && Near(base.x, 850.0f), "lowered a quarter of a metre as well");
	closer.distance = 1.0f;
	base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(ViewIsCloser(closer) && Near(base.z, 135.0f) && Near(base.x, 700.0f) && Near(base.y, 2040.0f),
	      "lowered alone: the camera's place, lower");
	closer.raise = 0.0f;

	closer.distance = 0.1f;
	base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(Near(base.x, 910.0f), "a factor below the smallest taken: three tenths of the distance");
	const game::Vector over{850.0f, 2040.0f, 150.0f};  // aiming: the game's camera 1.5 m behind
	closer.distance = 0.3f;
	base = ViewBase(over, 0.0f, figure, true, closer, 100.0f);
	Check(Near(base.x, 930.0f) && Near(base.y, 2040.0f), "a camera that is near already: not nearer than 70 cm behind the figure");
	const game::Vector tight{950.0f, 2040.0f, 150.0f};  // the game's own camera 50 cm behind
	base = ViewBase(tight, 0.0f, figure, true, closer, 100.0f);
	Check(Near(base.x, 950.0f), "the game's camera nearer than that itself: left where it is");

	closer.distance = 1.5f;
	base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(Near(base.x, camera.x) && Near(base.y, camera.y), "a factor above one: never further back than the game's camera - it could stand in a wall");

	closer.distance = 0.5f;
	closer.raise = 0.3f;
	const game::Vector film{100.0f, 2000.0f, 400.0f};  // 9 m from the figure
	base = ViewBase(film, 0.0f, figure, true, closer, 100.0f);
	Check(base.x == film.x && base.y == film.y && base.z == film.z, "a camera far from the figure - a film's: left as it is, not raised either");
	base = ViewBase(camera, 0.0f, figure, false, closer, 100.0f);
	Check(base.x == camera.x && base.z == camera.z, "the figure's place not known: the camera's place");
	base = ViewBase(camera, 0.0f, figure, true, closer, 0.0f);
	Check(base.x == camera.x && base.z == camera.z, "no scale: the camera's place");
	base = ViewBase(figure, 0.0f, figure, true, closer, 100.0f);
	Check(base.x == figure.x && base.y == figure.y && Near(base.z, 130.0f), "the camera on the figure's own place: nowhere to step, raised only");
	base = ViewBase(camera, 0.0f, figure, true, closer, 50.0f);
	Check(Near(base.x, 850.0f) && Near(base.z, 175.0f), "another scale: the share is the same, the raise in that scale's units");

	std::printf("How much of it, while the view goes forward\n");
	closer.distance = 0.5f;
	closer.raise = -0.2f;
	closer.share = 0.5f;
	base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(Near(base.x, 775.0f) && Near(base.z, 150.0f), "half in effect: half the step forward, half the lowering");
	closer.share = 0.0f;
	base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(base.x == camera.x && base.z == camera.z, "none in effect: the camera's place");
	closer.share = 3.0f;
	base = ViewBase(camera, 0.0f, figure, true, closer, 100.0f);
	Check(Near(base.x, 850.0f) && Near(base.z, 140.0f), "more than all: all");

	std::printf("Whether the camera follows the figure\n");
	CameraDoing doing;
	Check(!FollowsFigure(doing, true, 5.0f), "no state to read: it does not, whatever it did before");
	doing.known = true;
	doing.kind = 2;
	doing.mode = 10;
	Check(FollowsFigure(doing, false, 0.0f), "the figure's camera, standing: it does");
	doing.mode = 11;
	Check(FollowsFigure(doing, false, 0.0f), "aiming: it does");
	doing.mode = 249;
	Check(!FollowsFigure(doing, true, 5.0f), "the figure's kind in a film's mode: it does not");
	doing.mode = 248;
	Check(!FollowsFigure(doing, true, 5.0f), "the first of the film's modes");
	doing.mode = 250;
	Check(!FollowsFigure(doing, true, 5.0f), "the last of them");
	doing.mode = 247;
	Check(FollowsFigure(doing, false, 0.0f), "the mode before them: it does");
	doing.mode = 251;
	Check(FollowsFigure(doing, false, 0.0f), "the mode after them: it does");
	doing.kind = 8;
	doing.mode = 249;
	Check(!FollowsFigure(doing, true, 5.0f), "a shot the game directs (the mission's entry): it does not");
	doing.kind = 3;
	doing.mode = 384;
	Check(!FollowsFigure(doing, true, 5.0f), "the camera behind a menu: it does not");
	doing.kind = 4;
	doing.mode = 0;
	Check(FollowsFigure(doing, true, 0.0f), "between two cameras, after the figure's: it still does");
	Check(!FollowsFigure(doing, false, 0.3f), "between two cameras, just after a directed shot: it still does not");
	Check(!FollowsFigure(doing, false, 0.99f), "nearly a second after the shot: not yet");
	Check(FollowsFigure(doing, false, 1.0f), "a second after it, the camera at rest behind the figure: it does");

	std::printf("The way forward\n");
	Check(CloserShare(0.0f, true, 0.1f) == 0.25f, "a tenth of a second on: a quarter of the way");
	Check(CloserShare(0.9f, true, 0.1f) == 1.0f, "never past all of it");
	Check(CloserShare(1.0f, true, 0.013f) == 1.0f, "there: it stays");
	Check(CloserShare(0.5f, true, 0.0f) == 0.5f, "no time gone: as it was");
	Check(CloserShare(0.5f, true, -1.0f) == 0.5f, "a clock that went back: as it was");
	Check(CloserShare(1.0f, false, 0.013f) == 0.0f, "the camera no longer the figure's: back at once");

	std::printf("The view from the figure's head\n");
	{
		// The figure at (1000, 2000, 100), the camera 3 m behind and 0.4 m
		// beside it, looking along +x; a hundred units to the metre.
		HeadView head;
		CloserView nearer;
		nearer.distance = 0.5f;
		game::Vector at = ViewPlace(camera, 0.0f, figure, true, true, head, nearer, 100.0f);
		Check(Near(at.x, 850.0f) && Near(at.y, 2040.0f), "not switched to: the nearer view as before");
		head.on = true;
		head.height = 0.6f;
		head.ahead = 0.15f;
		at = ViewPlace(camera, 0.0f, figure, true, true, head, nearer, 100.0f);
		Check(Near(at.x, 1015.0f) && Near(at.y, 2000.0f), "switched to: on the figure's place, a hand ahead along the camera's heading");
		Check(Near(at.z, 160.0f), "and as high above its place as its eyes are");
		at = ViewPlace(camera, 1.5707963f, figure, true, true, head, nearer, 100.0f);
		Check(Near(at.x, 1000.0f) && Near(at.y, 2015.0f), "the camera turned a quarter: ahead is where it looks now");
		head.ahead = -1.0f;
		at = ViewPlace(camera, 0.0f, figure, true, true, head, nearer, 100.0f);
		Check(Near(at.x, 900.0f) && Near(at.y, 2000.0f) && Near(at.z, 160.0f), "a place behind the head: a metre back, at the eyes' height");
		head.ahead = 0.15f;
		at = ViewPlace(camera, 0.0f, figure, true, true, head, nearer, 50.0f);
		Check(Near(at.x, 1007.5f) && Near(at.z, 130.0f), "another scale: metres are metres");

		nearer.share = 0.0f;
		at = ViewPlace(camera, 0.0f, figure, true, false, head, nearer, 100.0f);
		Check(at.x == camera.x && at.y == camera.y && at.z == camera.z,
		      "a shot the game directs: the game's camera, whatever is switched on");
		nearer.share = 1.0f;
		at = ViewPlace(camera, 0.0f, figure, false, true, head, nearer, 100.0f);
		Check(at.x == camera.x && at.y == camera.y && at.z == camera.z, "the figure's place not known: the game's camera");
		at = ViewPlace(camera, 0.0f, figure, true, true, head, nearer, 0.0f);
		Check(at.x == camera.x && at.y == camera.y && at.z == camera.z, "no scale: the game's camera");
		const game::Vector far{figure.x - 900.0f, figure.y, figure.z};
		at = ViewPlace(far, 0.0f, figure, true, true, head, nearer, 100.0f);
		Check(at.x == far.x && at.y == far.y && at.z == far.z, "a camera 9 m from the figure is not the one behind it: left alone");
		const game::Vector above{figure.x - 100.0f, figure.y, figure.z + 2000.0f};
		at = ViewPlace(above, 0.0f, figure, true, true, head, nearer, 100.0f);
		Check(Near(at.x, 1015.0f) && Near(at.z, 160.0f), "how high the camera is does not count: the head is where the figure is");
		Check(ViewFromHead(head, true, true, camera, figure, 100.0f), "the view is the head's: said so");
		Check(!ViewFromHead(head, false, true, camera, figure, 100.0f), "and not in a directed shot");
		head.on = false;
		Check(!ViewFromHead(head, true, true, camera, figure, 100.0f), "nor when it is not switched to");

		std::printf("The view at the figure's own eyes\n");
		head.on = true;
		head.eyesKnown = true;
		head.eyes = {30.0f, -5.0f, 68.0f};
		at = ViewPlace(camera, 0.0f, figure, true, true, head, nearer, 100.0f);
		Check(Near(at.z, 168.0f), "the eyes known: as high as they are, whatever the height says");
		Check(Near(at.x, 1000.0f) && Near(at.y, 2000.0f),
		      "straight over the place: the body is drawn with its eyes there (vr/FigureBonesGame.cpp), its lean does not move the view");
		at = ViewPlace(camera, 1.5707963f, figure, true, true, head, nearer, 100.0f);
		Check(Near(at.x, 1000.0f) && Near(at.y, 2000.0f) && Near(at.z, 168.0f), "nor the camera's heading: no hand ahead");
		nearer.share = 0.0f;
		at = ViewPlace(camera, 0.0f, figure, true, false, head, nearer, 100.0f);
		Check(at.x == camera.x && at.z == camera.z, "a shot the game directs: still the game's camera");
		nearer.share = 1.0f;
		head.eyesKnown = false;
		at = ViewPlace(camera, 0.0f, figure, true, true, head, nearer, 100.0f);
		Check(Near(at.z, 160.0f), "not known: the height and the hand ahead as before");
	}

	std::printf("The eyes followed smoothly\n");
	{
		EyesFollow follow;
		game::Vector eyes{0.0f, 0.0f, 0.0f};
		Check(!follow.Known(eyes), "nothing seen yet: not known");
		follow.Step({10.0f, 0.0f, 60.0f}, 0.011f);
		Check(follow.Known(eyes) && Near(eyes.z, 60.0f) && Near(eyes.x, 10.0f), "the first seen: taken as it is");
		follow.Step({10.0f, 0.0f, 63.0f}, 0.011f);
		follow.Known(eyes);
		Check(eyes.z > 60.0f && eyes.z < 60.5f, "a bob of 3 cm in a frame: followed by a little only");
		for (int i = 0; i < 200; ++i) {
			follow.Step({10.0f, 0.0f, 40.0f}, 0.011f);
		}
		follow.Known(eyes);
		Check(Near(eyes.z, 40.0f, 0.1f), "a crouch held two seconds: there");
		follow.Step({10.0f, 0.0f, 40.0f}, 0.0f);
		follow.Step({10.0f, 0.0f, 40.0f}, -1.0f);
		follow.Known(eyes);
		Check(Near(eyes.z, 40.0f, 0.1f), "no time gone, or a clock that went back: as it was");
		follow.Step({500.0f, 0.0f, 40.0f}, 0.011f);
		follow.Known(eyes);
		Check(Near(eyes.x, 500.0f), "a jump of metres (another model, a cut): taken at once");
		follow.Forget();
		Check(!follow.Known(eyes), "forgotten: not known");
	}

	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
