// Checks where the interface's plane lies in an eye's picture (vr/HudPlacement.h).

#include <cmath>
#include <cstdio>

#include "vr/HudPlacement.h"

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

Pose EyeAt(float x) {
	Pose eye;
	eye.position = {x, 0.0f, 0.0f};
	return eye;
}

// A frame 2000 pixels wide and high rendered with a frustum of 45 degrees to
// each side: 1000 pixels to the unit of tangent.
const CentredFrustum kFrustum{1.0f, 1.0f};
constexpr UInt32 kSide = 2000;

void TestCentred() {
	std::printf("An eye in the head's middle\n");
	HudPlane plane;
	plane.distance = 2.0f;
	plane.widthDegrees = 53.130102f;  // tan of the half angle: 0.5
	plane.aspect = 2.0f;
	const HudRect rect = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(rect.width == 1000 && rect.height == 500, "half a tangent to each side is 1000 pixels, the shape is the plane's");
	Check(rect.x == 500 && rect.y == 750, "in the middle of the picture");
}

void TestParallax() {
	std::printf("The eyes' offsets\n");
	HudPlane plane;
	plane.distance = 2.0f;
	plane.widthDegrees = 53.130102f;
	plane.aspect = 2.0f;
	// 32 mm to the left of the head's middle: the plane's middle is 0.016 of
	// a tangent to the eye's right, 16 pixels.
	const HudRect left = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(-0.032f));
	const HudRect right = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.032f));
	Check(left.x == 516 && right.x == 484, "the left eye sees the plane to its right, the right eye to its left");
	Check(left.y == right.y && left.width == right.width && left.height == right.height, "same height and size for both");

	plane.distance = 1.0f;
	const HudRect near = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(-0.032f));
	Check(near.x == 532, "a nearer plane: more of an offset");
	Check(near.width == 1000, "and the same angle wide");
}

void TestHeight() {
	std::printf("A plane below the horizon\n");
	HudPlane plane;
	plane.distance = 2.0f;
	plane.widthDegrees = 53.130102f;
	plane.aspect = 2.0f;
	plane.lowerDegrees = 26.565051f;  // tan: 0.5
	const HudRect rect = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(rect.y == 1250, "half a tangent down is 500 pixels down");
}

void TestLimits() {
	std::printf("Limits\n");
	HudPlane plane;
	plane.distance = 0.0f;
	plane.widthDegrees = 53.130102f;
	plane.aspect = 2.0f;
	const HudRect nearest = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(-0.032f));
	Check(nearest.x == 500 + 128, "no distance is taken as the nearest allowed, a quarter of a metre");

	plane.distance = 2.0f;
	plane.widthDegrees = 170.0f;
	const HudRect widest = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(widest.x >= 0 && widest.x + widest.width <= static_cast<SInt32>(kSide), "a plane wider than the picture is made to fit");
	Check(std::abs(widest.width - 2 * widest.height) <= 2, "with its shape kept");

	plane.widthDegrees = 53.130102f;
	plane.lowerDegrees = 80.0f;
	const HudRect lowest = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(lowest.y + lowest.height <= static_cast<SInt32>(kSide) && lowest.height == 500, "a plane below the picture is moved up into it");

	plane.lowerDegrees = 0.0f;
	const HudRect none = PlaceHud(plane, kFrustum, 0, kSide, EyeAt(0.0f));
	Check(none.width == 0 && none.height == 0, "no picture: no place");
	const HudRect flat = PlaceHud(plane, CentredFrustum{0.0f, 1.0f}, kSide, kSide, EyeAt(0.0f));
	Check(flat.width == 0 && flat.height == 0, "no frustum: no place");
	plane.aspect = 0.0f;
	const HudRect shapeless = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(shapeless.width == 1000 && std::abs(shapeless.height - 562) <= 1, "no shape is taken as 16:9");
}

void TestViewport() {
	std::printf("The viewport the game lays its stage out in\n");
	HudPlane stage;
	stage.distance = 2.0f;
	stage.widthDegrees = 53.130102f;  // the stage: half a tangent to each side
	stage.aspect = 2.0f;

	// A frame as wide as high: the game puts its stage across the whole width
	// of the viewport, in the middle of its height. The viewport is as wide
	// as the stage and has the frame's shape.
	const HudRect square = PlaceHudViewport(stage, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(square.width == 1000 && square.height == 1000, "a square frame: the viewport is the stage's width, and square");
	Check(square.x == 500 && square.y == 500, "in the middle");

	// A frame wider than the stage (4:1 against 2:1): the stage fills the
	// viewport's height and half its width, so the viewport is twice as wide.
	const CentredFrustum wide{2.0f, 0.5f};
	const HudRect across = PlaceHudViewport(stage, wide, 4000, 1000, EyeAt(0.0f));
	Check(across.height == 500 && across.width == 2000, "a wide frame: the viewport is the stage's height, and the frame's shape");
	Check(across.x == 1000 && across.y == 250, "in the middle");

	const HudRect shifted = PlaceHudViewport(stage, kFrustum, kSide, kSide, EyeAt(-0.032f));
	Check(shifted.x == 516 && shifted.width == 1000, "the eye's offset moves the viewport as it moves the plane");

	const HudRect none = PlaceHudViewport(stage, kFrustum, kSide, 0, EyeAt(0.0f));
	Check(none.width == 0 && none.height == 0, "no frame: no viewport");
}

void TestShape() {
	std::printf("The shape the viewport is given\n");
	Check(ShapeFor(false, true) == HudShape::Stage, "nobody before us, the whole frame: the game stretches its stage over the viewport");
	Check(ShapeFor(false, false) == HudShape::Stage, "nobody before us, a part of the frame: the stage's shape all the same");
	Check(ShapeFor(true, false) == HudShape::Stage, "a plugin before us cut the viewport to the stage's shape: it scales nothing else");
	Check(ShapeFor(true, true) == HudShape::Frame, "a plugin before us left the whole frame: it fits the stage into the frame's shape itself");

	HudPlane stage;
	stage.distance = 2.0f;
	stage.widthDegrees = 53.130102f;
	stage.aspect = 2.0f;
	const HudRect asStage = PlaceInterface(HudShape::Stage, stage, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(asStage.width == 1000 && asStage.height == 500 && asStage.y == 750, "the stage's shape: the plane itself");
	const HudRect asFrame = PlaceInterface(HudShape::Frame, stage, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(asFrame.width == 1000 && asFrame.height == 1000 && asFrame.y == 500, "the frame's shape: as wide, and square as the frame");
}

}  // namespace

int main() {
	TestShape();
	TestCentred();
	TestParallax();
	TestHeight();
	TestLimits();
	TestViewport();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
