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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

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

void TestOnePictureForBothEyes() {
	std::printf("One picture for both eyes\n");
	HudPlane stage;
	stage.distance = 2.0f;
	stage.widthDegrees = 53.130102f;
	stage.aspect = 2.0f;
	// The picture holds the plane as the head's middle sees it; an eye 32 mm
	// to the left has to see it 16 pixels further right - 0.008 of the frame.
	const float left = PlaneShift(HudShape::Stage, stage, kFrustum, kSide, kSide, EyeAt(-0.032f));
	const float right = PlaneShift(HudShape::Stage, stage, kFrustum, kSide, kSide, EyeAt(0.032f));
	Check(std::fabs(left - 0.008f) < 1e-4f && std::fabs(right + 0.008f) < 1e-4f, "the plane's place in an eye against its place for the head's middle");
	Check(PlaneShift(HudShape::Stage, stage, kFrustum, 0, kSide, EyeAt(-0.032f)) == 0.0f, "no frame: no shift");

	// The eye's rectangle of the picture is moved the other way: what lay at
	// u then lies further right in what the eye is shown.
	const EyeBounds eye{0.2f, 0.1f, 0.8f, 0.9f};
	const EyeBounds moved = ShiftBounds(eye, 0.008f);
	Check(std::fabs(moved.uMin - 0.192f) < 1e-6f && std::fabs(moved.uMax - 0.792f) < 1e-6f, "the rectangle moves against the shift");
	Check(moved.vMin == eye.vMin && moved.vMax == eye.vMax, "and keeps its height");
	const EyeBounds atEdge = ShiftBounds(EyeBounds{0.0f, 0.0f, 0.9f, 1.0f}, 0.008f);
	Check(atEdge.uMin == 0.0f && std::fabs(atEdge.uMax - 0.892f) < 1e-6f, "at the picture's edge it ends there");
	const EyeBounds atOtherEdge = ShiftBounds(EyeBounds{0.1f, 0.0f, 1.0f, 1.0f}, -0.008f);
	Check(atOtherEdge.uMax == 1.0f && std::fabs(atOtherEdge.uMin - 0.108f) < 1e-6f, "at the other edge too");
}

void TestInRoom() {
	std::printf("A plane that stands in the room\n");
	HudPlane plane;
	plane.distance = 2.0f;
	plane.widthDegrees = 53.130102f;  // 1000 pixels wide, 500 high, at (500, 750) for a head that looks at it
	plane.aspect = 2.0f;
	const float degrees = 3.14159265f / 180.0f;
	const auto place = [&plane](const Pose& head) {
		return PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.0f), PlaneCentreInRoom(plane, head));
	};
	HudRect rect = place(Pose{});
	const HudRect ahead = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(rect.x == ahead.x && rect.y == ahead.y && rect.width == ahead.width && rect.height == ahead.height,
	      "the head at the reference, looking straight: where the plane that follows the head is");
	Check(Near(PlaneCentreAhead(plane).z, -2.0f) && PlaneCentreAhead(plane).x == 0.0f, "which is two metres ahead");

	rect = place(YawPose(10.0f * degrees));  // the head turns left
	Check(rect.x == 676 && rect.y == 750, "the head 10 degrees to the left: the plane 176 pixels to the right, the tangent of 10 degrees");
	Check(rect.width == 1000 && rect.height == 500, "as large as before");
	rect = place(YawPose(-10.0f * degrees));
	Check(rect.x == 324, "to the right: the plane to the left");
	rect = place(PitchPose(10.0f * degrees));
	Check(rect.y == 926 && rect.x == 500, "the head looks up: the plane lower in the picture");
	rect = place(RollPose(20.0f * degrees));
	Check(rect.x == 500 && rect.y == 750 && rect.width == 1000, "a tilted head: the plane's middle stays, the rectangle stays upright");

	rect = place(YawPose(60.0f * degrees));
	Check(rect.x == 1000 && rect.width == 1000, "turned further than the picture reaches: the plane stops at the picture's edge");
	rect = place(YawPose(-60.0f * degrees));
	Check(rect.x == 0, "and at the other edge the other way");
	rect = place(YawPose(120.0f * degrees));
	Check(rect.x == 1000 && rect.width == 1000 && rect.height == 500, "the plane behind the head: at the edge it left by, not gone");
	rect = place(YawPose(-120.0f * degrees));
	Check(rect.x == 0, "behind, the other way round");
	rect = place(PitchPose(80.0f * degrees));
	Check(rect.y == 1500, "looking far up: at the lower edge");

	Pose leaning;
	leaning.position = {0.1f, 0.0f, 0.0f};
	rect = place(leaning);
	Check(rect.x == 450, "the head a hand's width to the right: the plane 50 pixels to the left");

	// Each eye still sees it a little to its own side: that is its distance.
	const Pose turned = YawPose(10.0f * degrees);
	const HudRect left = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(-0.032f), PlaneCentreInRoom(plane, turned));
	const HudRect right = PlaceHud(plane, kFrustum, kSide, kSide, EyeAt(0.032f), PlaneCentreInRoom(plane, turned));
	Check(left.x > right.x && left.x - right.x >= 30 && left.x - right.x <= 34, "the eyes' offsets stay");

	plane.lowerDegrees = 26.565051f;  // half a tangent below straight ahead
	Check(place(Pose{}).y == 1250, "a plane set lower stands lower in the room too");
	const HudRect shaped = PlaceInterface(HudShape::Frame, plane, kFrustum, kSide, kSide, EyeAt(0.0f),
	                                      PlaneCentreInRoom(plane, YawPose(10.0f * degrees)));
	const HudRect shapedAhead = PlaceInterface(HudShape::Frame, plane, kFrustum, kSide, kSide, EyeAt(0.0f));
	Check(shaped.x == shapedAhead.x + 176 && shaped.width == shapedAhead.width, "the frame's shape moves as the stage's does");
	Check(PlaneShift(HudShape::Stage, plane, kFrustum, kSide, kSide, EyeAt(-0.032f), PlaneCentreInRoom(plane, turned)) > 0.0f,
	      "and one picture for both eyes is shifted by the eye's own view of it");

	std::printf("When the plane stands in the room\n");
	Check(PlaneStands(true, true, true), "a scene covers the game, the setting is on, straight ahead is known: in the room");
	Check(!PlaneStands(false, true, true), "the setting off: with the head");
	Check(!PlaneStands(true, false, true), "the game's own interface over the world: with the head - the reticle is the gaze");
	Check(!PlaneStands(true, true, false), "no reference yet: with the head");
}

void TestPointOnStage() {
	std::printf("A point of the world on the stage\n");
	HudPlane plane;
	plane.distance = 2.0f;
	plane.widthDegrees = 53.130102f;  // half a tangent to each side
	plane.aspect = 2.0f;              // a quarter of a tangent up and down
	StagePoint point = PointOnStage(plane, 0.0f, 0.0f, 10.0f);
	Check(point.ahead && Near(point.u, 0.5f) && Near(point.v, 0.5f), "straight ahead of the head: the stage's middle");
	point = PointOnStage(plane, 5.0f, 0.0f, 10.0f);
	Check(Near(point.u, 1.0f) && Near(point.v, 0.5f), "half a tangent to the right: the stage's right edge");
	point = PointOnStage(plane, -2.5f, 0.0f, 10.0f);
	Check(Near(point.u, 0.25f), "a quarter of a tangent to the left: a quarter of the way in");
	point = PointOnStage(plane, 0.0f, 2.5f, 10.0f);
	Check(Near(point.v, 0.0f) && Near(point.u, 0.5f), "a quarter of a tangent up: the stage's top edge");
	point = PointOnStage(plane, 0.0f, -1.25f, 10.0f);
	Check(Near(point.v, 0.75f), "below: lower on the stage");
	point = PointOnStage(plane, 500.0f, 0.0f, 1000.0f);
	Check(Near(point.u, 1.0f), "how far away does not matter, only the direction");
	point = PointOnStage(plane, 20.0f, 0.0f, 10.0f);
	Check(point.ahead && point.u > 1.0f, "further to the side than the plane reaches: off the stage, for the game to deal with");

	point = PointOnStage(plane, 1.0f, 0.0f, -5.0f);
	Check(!point.ahead && point.u > 5.0f, "behind the head, to the right: far off the stage's right");
	point = PointOnStage(plane, -1.0f, 0.0f, -5.0f);
	Check(!point.ahead && point.u < -5.0f, "behind, to the left: far off its left");
	point = PointOnStage(plane, 0.0f, 0.0f, 0.0f);
	Check(!point.ahead, "at the head itself: nowhere ahead");

	std::printf("Where the mark is put\n");
	// A viewport of 2000x1000 pixels.
	float x = 1200.0f, y = 400.0f;
	Check(MarkByHead(x, y, 2000.0f, 1000.0f, PointOnStage(plane, -2.5f, 0.0f, 10.0f)) && Near(x, 500.0f) && Near(y, 500.0f),
	      "a point the game's camera has in its picture: put where the head sees it");
	x = 1200.0f, y = 400.0f;
	Check(MarkByHead(x, y, 2000.0f, 1000.0f, PointOnStage(plane, 20.0f, 0.0f, 10.0f)) && Near(x, 1940.0f) && Near(y, 500.0f),
	      "beyond the plane's reach for the head: held at the stage's edge on that side - it stays in the picture for the game");
	x = 1200.0f, y = 400.0f;
	Check(MarkByHead(x, y, 2000.0f, 1000.0f, PointOnStage(plane, 0.0f, -20.0f, 10.0f)) && Near(y, 970.0f), "below it: at the lower edge");
	x = 1200.0f, y = 400.0f;
	Check(MarkByHead(x, y, 2000.0f, 1000.0f, PointOnStage(plane, -1.0f, 0.0f, -5.0f)) && Near(x, 60.0f), "behind the head, to the left: at the left edge");
	x = 2500.0f, y = 400.0f;
	Check(!MarkByHead(x, y, 2000.0f, 1000.0f, PointOnStage(plane, 0.0f, 0.0f, 10.0f)) && x == 2500.0f && y == 400.0f,
	      "a point off the game's own picture: left as it is - what the game does with such a point stays the game's");
	x = 1200.0f, y = -1.0f;
	Check(!MarkByHead(x, y, 2000.0f, 1000.0f, PointOnStage(plane, 0.0f, 0.0f, 10.0f)) && y == -1.0f, "above its picture: left as well");
	x = 0.0f, y = 1000.0f;
	Check(MarkByHead(x, y, 2000.0f, 1000.0f, PointOnStage(plane, 0.0f, 0.0f, 10.0f)) && Near(x, 1000.0f), "on its very edge counts as in it");
	x = 5.0f, y = 5.0f;
	Check(!MarkByHead(x, y, 0.0f, 1000.0f, PointOnStage(plane, 0.0f, 0.0f, 10.0f)) && x == 5.0f, "no viewport: nothing");

	plane.lowerDegrees = 14.036243f;  // a quarter of a tangent below straight ahead
	point = PointOnStage(plane, 0.0f, 0.0f, 10.0f);
	Check(Near(point.v, 0.0f), "a plane set a quarter of a tangent lower: straight ahead is its top edge");
	point = PointOnStage(plane, 0.0f, -2.5f, 10.0f);
	Check(Near(point.v, 0.5f), "and its middle is where the head looks that much down");
}

void TestStandingStage() {
	std::printf("A point on a stage that stands in the room\n");
	HudPlane plane;
	plane.distance = 2.0f;
	plane.widthDegrees = 53.130102f;  // half a tangent to each side: 2 m wide at 2 m
	plane.aspect = 2.0f;              // 1 m high
	Pose head;                        // at the reference, looking its way
	StagePoint point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(OnStage(point) && Near(point.u, 0.5f) && Near(point.v, 0.5f), "the head at the reference, looking ahead: the stage's middle");
	point = PointOnStandingStage(plane, head, 5.0f, 0.0f, 10.0f);
	Check(Near(point.u, 1.0f), "half a tangent to the right: its right edge - as for a stage that goes with the head");

	// The head turned 45 degrees to the left looks past the stage's left edge;
	// what is half a tangent right of ITS straight ahead...
	head = YawPose(0.78539816f);
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(point.ahead && !OnStage(point) && Near(point.u, 0.0f - 0.5f), "the head turned 45 degrees left: it looks a stage's width left of the middle, off the stage");
	point = PointOnStandingStage(plane, head, 1.0f, 0.0f, 1.0f);
	Check(OnStage(point) && Near(point.u, 0.5f), "what lies 45 degrees to its right is the stage's middle: the stage has not turned with it");

	// The head leaned half a metre to the right, looking straight on.
	head = Pose{};
	head.position = {0.5f, 0.0f, 0.0f};
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(Near(point.u, 0.75f) && Near(point.v, 0.5f), "the head half a metre to the right: its straight ahead meets the stage a quarter further right");
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1000.0f);
	Check(Near(point.u, 0.75f), "how far the point is does not matter");
	// A far point straight ahead of the reference, seen from there: the line
	// to it crosses the stage between the head's place and the middle.
	point = PointOnStandingStage(plane, head, -0.5f, 0.0f, 4.0f);
	Check(Near(point.u, 0.625f), "a point 4 m ahead of the reference, seen from half a metre beside it: halfway between");
	// Up a quarter of a metre: the line of sight meets the stage halfway to
	// its top edge; up three quarters, above it.
	head.position = {0.0f, 0.25f, 0.0f};
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(Near(point.v, 0.25f) && OnStage(point), "the head a quarter of a metre up: halfway to the stage's top edge");
	head.position = {0.0f, 0.75f, 0.0f};
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(Near(point.v, -0.25f) && point.ahead && !OnStage(point), "three quarters up: over its top edge, off the stage");
	// Leaned a metre forward: the stage is a metre away, and larger for it.
	head.position = {0.0f, 0.0f, -1.0f};
	point = PointOnStandingStage(plane, head, 0.5f, 0.0f, 1.0f);
	Check(Near(point.u, 0.75f), "a metre nearer the stage: the same direction meets it nearer its middle");

	head = YawPose(3.14159265f);
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(!point.ahead && !OnStage(point), "the head turned round: its line of sight never meets the stage");
	head = YawPose(1.57079633f);
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(!point.ahead && point.u < -5.0f, "looking along the stage to the left: off its left");
	head = YawPose(-1.57079633f);
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(!point.ahead && point.u > 5.0f, "to the right: off its right");
	head = Pose{};
	head.position = {0.0f, 0.0f, -2.5f};
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(!point.ahead, "the head past the stage: nothing ahead of it is on the stage");

	plane.lowerDegrees = 14.036243f;  // the stage's middle half a metre below straight ahead
	head = Pose{};
	point = PointOnStandingStage(plane, head, 0.0f, 0.0f, 1.0f);
	Check(Near(point.v, 0.0f), "a stage set lower: straight ahead is its top edge");

	// An eye 3 cm left of the head's middle; the stage 2 m away and 2 m wide.
	plane.lowerDegrees = 0.0f;
	head = Pose{};
	const Vec3 leftEye{-0.03f, 0.0f, 0.0f};
	float du = 9.0f, dv = 9.0f;
	Check(EyeShiftOnStage(plane, head, leftEye, 0.0f, 0.0f, 10.0f, du, dv) && Near(du, -0.012f) && Near(dv, 0.0f),
	      "a point 10 m off, the stage at 2 m: the left eye's line meets the stage 2.4 cm left of the middle's");
	Check(EyeShiftOnStage(plane, head, leftEye, 0.0f, 0.0f, 2.0f, du, dv) && Near(du, 0.0f), "a point at the stage's own depth: the same place for the eye");
	Check(EyeShiftOnStage(plane, head, leftEye, 0.0f, 0.0f, 1.0f, du, dv) && Near(du, 0.015f),
	      "a point before the stage: the left eye's line meets it to the right - the eyes cross");
	Check(EyeShiftOnStage(plane, head, {0.03f, 0.0f, 0.0f}, 0.0f, 0.0f, 10.0f, du, dv) && Near(du, 0.012f), "the right eye: the other way");
	Check(EyeShiftOnStage(plane, head, leftEye, 3.0f, 1.0f, 10.0f, du, dv) && Near(du, -0.012f) && Near(dv, 0.0f),
	      "a point off to the side, as far ahead: the same move");
	Check(EyeShiftOnStage(plane, head, leftEye, 0.0f, 0.0f, 100000.0f, du, dv) && Near(du, -0.015f),
	      "a point very far off: the eye's own distance from the middle, no more");
	Check(!EyeShiftOnStage(plane, head, leftEye, 0.0f, 0.0f, -5.0f, du, dv), "a point behind the head: no place on the stage");

	StagePoint inner;
	inner.ahead = true;
	inner.u = 0.25f, inner.v = 1.0f;
	StagePoint outer = WithinPicture(inner, 1.0f, 0.5f);
	Check(outer.ahead && Near(outer.u, 0.25f) && Near(outer.v, 0.75f),
	      "a stage that is the middle half of a picture's height: its lower edge is three quarters down the picture");
	inner.v = 2.0f;
	Check(OnStage(WithinPicture(inner, 1.0f, 0.25f)) && !OnStage(inner), "a point below the stage can still be on a taller picture");
	outer = WithinPicture(inner, 1.0f, 1.0f);
	Check(Near(outer.u, inner.u) && Near(outer.v, inner.v), "the picture is the stage: the point stays");
	inner.u = 0.0f, inner.v = 0.5f;
	Check(Near(WithinPicture(inner, 0.5f, 1.0f).u, 0.25f), "the same across, for a picture wider than the stage");

	StagePoint edge;
	edge.ahead = true;
	edge.u = 1.0f, edge.v = 0.0f;
	Check(OnStage(edge), "its very corner is on it");
	edge.u = 1.01f;
	Check(!OnStage(edge), "a little past the right edge is not");
	edge.u = 0.5f, edge.v = -0.01f;
	Check(!OnStage(edge), "nor above the top");
	edge.v = 0.5f, edge.ahead = false;
	Check(!OnStage(edge), "nor a point that is not ahead");
}

}  // namespace

int main() {
	TestStandingStage();
	TestPointOnStage();
	TestInRoom();
	TestOnePictureForBothEyes();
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
