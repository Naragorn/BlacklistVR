#pragma once

#include <cmath>

#include "core/Types.h"
#include "vr/EyeProjection.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// Where the game's interface - the HUD, the menus - lies in an eye's picture.
//
// The game draws its interface flat over the frame. Drawn at the same place
// of both eyes' pictures it would sit infinitely far away, and its edges
// would fall outside what an eye sees. So it gets a place in the room: a
// plane straight ahead of the head, `distance` metres away and
// `widthDegrees` wide, optionally `lowerDegrees` below the horizon. Each eye
// sees that plane a little to the side of its own axis - further the nearer
// the plane is - and that difference between the eyes is what puts it at
// its distance.
//
// The eye's picture is rendered with a centred frustum (vr/EyeProjection.h),
// so a direction's tangent maps to a pixel linearly, and the plane - seen
// from an eye that looks the head's way - is a rectangle.
//
//
// Where the plane is. The game's own interface over the world - the reticle,
// the counters - goes with the head: the reticle is where the head looks, and
// that is where a shot goes (vr/GazeAim.h). A scene that covers the game - a
// menu, a dialog, a loading screen - stands in the room instead, ahead of
// the recenter reference, like a screen one sits before: the head looks over
// it, and it stays. What is moved is the rectangle's place in the picture; it
// stays upright and as large as it is seen from straight on (the game draws
// its stage into a viewport, and a viewport is neither tilted nor a
// trapezium). Where the head has turned further than the picture reaches,
// the plane stops at the picture's edge and comes along.
//
// Pure; tests/HudPlacementTest.cpp.

struct HudPlane {
	float distance = 2.0f;       // metres from the head's middle
	float widthDegrees = 60.0f;  // the plane's width as an angle at the head
	float aspect = 16.0f / 9.0f; // its width over its height (the interface's stage is 1280x720)
	float lowerDegrees = 0.0f;   // its middle below straight ahead
};

// Nearer than this the eyes cannot hold a plane together.
constexpr float kNearestHud = 0.25f;

struct HudRect {
	SInt32 x = 0, y = 0, width = 0, height = 0;  // pixels of the frame, y from the top
};

// The plane's middle for a plane that goes with the head, in the head's axes
// (x right, y up, z back): straight ahead at its distance, lowered as set.
inline Vec3 PlaneCentreAhead(const HudPlane& plane) {
	const float distance = plane.distance > kNearestHud ? plane.distance : kNearestHud;
	const float toRadians = 3.14159265358979f / 180.0f;
	return {0.0f, -distance * std::tan(Clamp(plane.lowerDegrees, -89.0f, 89.0f) * toRadians), -distance};
}

// The same for a plane that stands in the room, ahead of the recenter
// reference. head: the head against that reference.
inline Vec3 PlaneCentreInRoom(const HudPlane& plane, const Pose& head) { return InPose(head, PlaneCentreAhead(plane)); }

// Whether the plane stands in the room: a scene covers the game (or the
// picture is no view of the world at all), the player wants it so
// ([VR] MenuScreen), and straight ahead is known.
inline bool PlaneStands(bool menuScreen, bool covered, bool referenceKnown) {
	return menuScreen && covered && referenceKnown;
}

// The game's marks on the world - on a person marked, on an objective - are
// drawn by the interface, at the place of the stage where the game's own
// camera sees the point. On a plane that goes with the head that place means
// nothing. Where the point lies on the stage as the HEAD sees it: `right`,
// `up` and `ahead` say where it is from the head, along the head's own axes,
// in any one unit; u and v are fractions of the stage, across from the left
// and down from the top. A point outside the plane's reach comes out beyond
// 0..1, for the game to deal with as it does with a point off its picture;
// one behind the head lies far off the side it is on, and is not ahead.
struct StagePoint {
	float u = 0.5f, v = 0.5f;
	bool ahead = false;
};

inline StagePoint PointOnStage(const HudPlane& plane, float right, float up, float ahead) {
	StagePoint point;
	if (!(ahead > 1e-4f)) {
		point.u = right < 0.0f ? -9.0f : 10.0f;
		return point;
	}
	const float aspect = plane.aspect > 1e-3f ? plane.aspect : 16.0f / 9.0f;
	const float toRadians = 3.14159265358979f / 180.0f;
	const float halfWidth = std::tan(Clamp(plane.widthDegrees, 1.0f, 178.0f) * 0.5f * toRadians);
	const float lower = std::tan(Clamp(plane.lowerDegrees, -89.0f, 89.0f) * toRadians);
	point.ahead = true;
	point.u = 0.5f + (right / ahead) / (2.0f * halfWidth);
	point.v = 0.5f - (up / ahead + lower) / (2.0f * halfWidth / aspect);
	return point;
}

// The same for a stage that stands in the room, ahead of the recenter
// reference, where the runtime draws it (vr/HudLayer.h): where the line from
// the head through the point meets the stage. head: the head against that
// reference, metres. right, up, ahead: where the point is from the head,
// along the head's own axes, in any one unit - straight ahead of the head
// (0, 0, 1) is where the head looks. A line that does not go towards the
// stage's plane - the head looks away from it, or is past it - meets nothing:
// far off the side it leans to, and not ahead.
inline StagePoint PointOnStandingStage(const HudPlane& plane, const Pose& head, float right, float up, float ahead) {
	const float distance = plane.distance > kNearestHud ? plane.distance : kNearestHud;
	// The line's direction in the reference's axes (x right, y up, z back);
	// the stage's plane is z = -distance.
	const Vec3 along = head.right * right + head.up * up + head.back * -ahead;
	const float toPlane = -distance - head.position.z;
	if (!(along.z < -1e-6f) || !(toPlane < -1e-4f)) {
		StagePoint none;
		none.u = along.x < 0.0f ? -9.0f : 10.0f;
		return none;
	}
	const float steps = toPlane / along.z;
	return PointOnStage(plane, head.position.x + along.x * steps, head.position.y + along.y * steps, distance);
}

// How far from the head's middle's point an EYE sees a point's line meet the
// standing stage (fractions of the stage, across and down): what moves a mark
// to its point's depth for that eye (render/LayerStereo.h). eyeInHead: the
// eye's place in the head's axes, metres. right, up, ahead: where the point
// is from the head's middle along the head's axes, METRES. False when the
// eye's line does not meet the stage.
inline bool EyeShiftOnStage(const HudPlane& plane, const Pose& head, Vec3 eyeInHead, float right, float up, float ahead,
                            float& du, float& dv) {
	const StagePoint middle = PointOnStandingStage(plane, head, right, up, ahead);
	Pose eye = head;
	eye.position = head.position + head.right * eyeInHead.x + head.up * eyeInHead.y + head.back * eyeInHead.z;
	const StagePoint seen = PointOnStandingStage(plane, eye, right - eyeInHead.x, up - eyeInHead.y, ahead + eyeInHead.z);
	if (!middle.ahead || !seen.ahead) {
		return false;
	}
	du = seen.u - middle.u;
	dv = seen.v - middle.v;
	return true;
}

// A point of the stage as a point of a picture the stage is the middle of:
// `across` and `down` say how much of the picture's width and height the
// stage takes (1, 1: the picture is the stage).
inline StagePoint WithinPicture(const StagePoint& onStage, float across, float down) {
	StagePoint point = onStage;
	point.u = 0.5f + (onStage.u - 0.5f) * across;
	point.v = 0.5f + (onStage.v - 0.5f) * down;
	return point;
}

// Whether a point lies on the stage: ahead, and inside its edges.
inline bool OnStage(const StagePoint& point) {
	return point.ahead && point.u >= 0.0f && point.u <= 1.0f && point.v >= 0.0f && point.v <= 1.0f;
}

// The place the interface is told for a point of the world. x, y: where the
// game's own camera sees the point, in the viewport's pixels - what the game
// would go by. Only a point that camera has in its picture is moved: whether
// a thing is "on the screen" stays the game's own decision (it shows a prompt
// and takes its key by that - with the SMI's prompt placed off the stage the
// map did not open, run win-marks-camera0 of 15:08). A point that is moved
// stays on the stage: where the head sees it, or at the stage's edge on that
// side. True when it was moved.
inline bool MarkByHead(float& x, float& y, float viewportWidth, float viewportHeight, const StagePoint& point) {
	if (!(viewportWidth > 0.0f) || !(viewportHeight > 0.0f) || x < 0.0f || y < 0.0f || x > viewportWidth ||
	    y > viewportHeight) {
		return false;
	}
	constexpr float kEdge = 0.03f;
	x = Clamp(point.u, kEdge, 1.0f - kEdge) * viewportWidth;
	y = Clamp(point.v, kEdge, 1.0f - kEdge) * viewportHeight;
	return true;
}

// eyeInHead: the eye's pose in the head (IVRSystem::GetEyeToHeadTransform).
// centreInHead: the plane's middle in the head's axes (PlaneCentreAhead,
// PlaneCentreInRoom). Without a picture or a frustum: an empty rectangle. A
// plane larger than the picture is made smaller with its shape kept; one that
// would leave the picture is moved back into it - at the edge it left by,
// also when it is behind the eye.
inline HudRect PlaceHud(const HudPlane& plane, const CentredFrustum& rendered, UInt32 frameWidth, UInt32 frameHeight,
                        const Pose& eyeInHead, Vec3 centreInHead) {
	HudRect rect;
	if (frameWidth == 0 || frameHeight == 0 || !Usable(rendered)) {
		return rect;
	}
	const float distance = plane.distance > kNearestHud ? plane.distance : kNearestHud;
	const float aspect = plane.aspect > 1e-3f ? plane.aspect : 16.0f / 9.0f;
	const float toRadians = 3.14159265358979f / 180.0f;
	const float halfWidthMetres = distance * std::tan(Clamp(plane.widthDegrees, 1.0f, 178.0f) * 0.5f * toRadians);

	const auto dot = [](Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	// How large it is: as the eye sees it from straight on.
	const float depth = -dot(PlaneCentreAhead(plane) - eyeInHead.position, eyeInHead.back);
	if (!(depth > 1e-3f)) {
		return rect;
	}
	// Where it is: its middle as the eye sees it, from the head's axes into
	// the eye's. Behind the eye it has no place in a picture; it is taken to
	// lie far out to the side it went.
	const Vec3 fromEye = centreInHead - eyeInHead.position;
	const float ahead = -dot(fromEye, eyeInHead.back);
	const float side = dot(fromEye, eyeInHead.right);
	const float outside = 1e6f;
	const float centreX = ahead > 1e-3f ? side / ahead : (side < 0.0f ? -outside : outside);
	const float centreY = ahead > 1e-3f ? dot(fromEye, eyeInHead.up) / ahead : 0.0f;

	// Pixels to the unit of tangent, each way.
	const float perTangentX = static_cast<float>(frameWidth) / (2.0f * rendered.halfWidth);
	const float perTangentY = static_cast<float>(frameHeight) / (2.0f * rendered.halfHeight);
	float width = 2.0f * halfWidthMetres / depth * perTangentX;
	float height = 2.0f * halfWidthMetres / aspect / depth * perTangentY;
	const float fit = Larger(width / static_cast<float>(frameWidth), height / static_cast<float>(frameHeight));
	if (fit > 1.0f) {
		width /= fit;
		height /= fit;
	}
	float left = (static_cast<float>(frameWidth) * 0.5f + centreX * perTangentX) - width * 0.5f;
	float top = (static_cast<float>(frameHeight) * 0.5f - centreY * perTangentY) - height * 0.5f;
	left = Clamp(left, 0.0f, static_cast<float>(frameWidth) - width);
	top = Clamp(top, 0.0f, static_cast<float>(frameHeight) - height);

	const auto round = [](float value) { return static_cast<SInt32>(value + 0.5f); };
	rect.x = round(left);
	rect.y = round(top);
	rect.width = round(width);
	rect.height = round(height);
	return rect;
}

inline HudRect PlaceHud(const HudPlane& plane, const CentredFrustum& rendered, UInt32 frameWidth, UInt32 frameHeight,
                        const Pose& eyeInHead) {
	return PlaceHud(plane, rendered, frameWidth, frameHeight, eyeInHead, PlaneCentreAhead(plane));
}

// The viewport of the frame's shape in which a 16:9 stage, laid out in its
// middle as large as fits, is the plane `stage` describes: across the whole
// width of a viewport that is narrower than 16:9, over the whole height of a
// wider one. For the case that something fits the stage into the frame's
// shape by itself (ShapeFor below).
inline HudRect PlaceHudViewport(const HudPlane& stage, const CentredFrustum& rendered, UInt32 frameWidth,
                                UInt32 frameHeight, const Pose& eyeInHead, Vec3 centreInHead) {
	if (frameWidth == 0 || frameHeight == 0) {
		return HudRect{};
	}
	const float stageAspect = stage.aspect > 1e-3f ? stage.aspect : 16.0f / 9.0f;
	const float frameAspect = static_cast<float>(frameWidth) / static_cast<float>(frameHeight);
	HudPlane viewport = stage;
	viewport.aspect = frameAspect;
	if (frameAspect > stageAspect) {
		// The stage fills the viewport's height: the viewport is wider than
		// the stage by the ratio of the two shapes.
		const float toRadians = 3.14159265358979f / 180.0f;
		const float half = std::tan(Clamp(stage.widthDegrees, 1.0f, 178.0f) * 0.5f * toRadians) * frameAspect / stageAspect;
		viewport.widthDegrees = 2.0f * std::atan(half) / toRadians;
	}
	return PlaceHud(viewport, rendered, frameWidth, frameHeight, eyeInHead, centreInHead);
}

inline HudRect PlaceHudViewport(const HudPlane& stage, const CentredFrustum& rendered, UInt32 frameWidth,
                                UInt32 frameHeight, const Pose& eyeInHead) {
	return PlaceHudViewport(stage, rendered, frameWidth, frameHeight, eyeInHead, PlaneCentreAhead(stage));
}

// Which shape the interface's viewport has to have for the stage to come
// out 16:9.
//
// The game itself stretches its stage over the whole viewport (measured
// 2026-11-27, run win-hud-plane: a viewport of the frame's shape, nobody
// else at the site, the stage 1.75 times too high). The 16:9 picture in the
// middle of a frame of another shape is a plugin's doing, at the same site
// (game/Sites.h, HudViewport), in one of two ways:
//   - it cuts the viewport to 16:9 (the Fusion Mod of 2024, always; the
//     Fusion Fix for menus and loading screens): what reaches us is a part
//     of the frame, and nothing else is scaled;
//   - it leaves the viewport and scales the interface's projection so that
//     the stage is 16:9 in a viewport of the frame's shape (the Fusion Fix
//     in the game, "ScaleUI", read in its WidescreenFix.ixx - not seen in a
//     run): what reaches us is the whole frame, behind its hook.
enum class HudShape { Stage, Frame };

inline HudShape ShapeFor(bool hookedBeforeUs, bool wholeFrame) {
	return hookedBeforeUs && wholeFrame ? HudShape::Frame : HudShape::Stage;
}

// The rectangle the interface's viewport gets for the eye being rendered.
inline HudRect PlaceInterface(HudShape shape, const HudPlane& stage, const CentredFrustum& rendered, UInt32 frameWidth,
                              UInt32 frameHeight, const Pose& eyeInHead, Vec3 centreInHead) {
	return shape == HudShape::Frame ? PlaceHudViewport(stage, rendered, frameWidth, frameHeight, eyeInHead, centreInHead)
	                                : PlaceHud(stage, rendered, frameWidth, frameHeight, eyeInHead, centreInHead);
}

inline HudRect PlaceInterface(HudShape shape, const HudPlane& stage, const CentredFrustum& rendered, UInt32 frameWidth,
                              UInt32 frameHeight, const Pose& eyeInHead) {
	return PlaceInterface(shape, stage, rendered, frameWidth, frameHeight, eyeInHead, PlaneCentreAhead(stage));
}

// One picture for both eyes - a loading screen, drawn once by another thread
// than the game's and shown to both eyes as it is. Its interface is drawn
// where the head's middle would see the plane; each eye then has to see that
// picture a little to the side, as it would see the plane.

// The head's middle as an eye: no offset, the head's own axes.
inline Pose HeadMiddle() { return Pose{}; }

// How far to the right the plane lies in an eye's picture against its place
// for the head's middle, as a fraction of the frame's width.
inline float PlaneShift(HudShape shape, const HudPlane& stage, const CentredFrustum& rendered, UInt32 frameWidth,
                        UInt32 frameHeight, const Pose& eyeInHead, Vec3 centreInHead) {
	if (frameWidth == 0 || frameHeight == 0) {
		return 0.0f;
	}
	const HudRect eye = PlaceInterface(shape, stage, rendered, frameWidth, frameHeight, eyeInHead, centreInHead);
	const HudRect middle = PlaceInterface(shape, stage, rendered, frameWidth, frameHeight, HeadMiddle(), centreInHead);
	return static_cast<float>(eye.x - middle.x) / static_cast<float>(frameWidth);
}

inline float PlaneShift(HudShape shape, const HudPlane& stage, const CentredFrustum& rendered, UInt32 frameWidth,
                        UInt32 frameHeight, const Pose& eyeInHead) {
	return PlaneShift(shape, stage, rendered, frameWidth, frameHeight, eyeInHead, PlaneCentreAhead(stage));
}

// The eye's rectangle of such a picture, moved so that the picture's content
// appears `shift` further right in what the eye is shown: the rectangle moves
// the other way. It ends at the picture's edges.
inline EyeBounds ShiftBounds(const EyeBounds& bounds, float shift) {
	EyeBounds moved = bounds;
	moved.uMin = Clamp01(bounds.uMin - shift);
	moved.uMax = Clamp01(bounds.uMax - shift);
	return moved;
}

}  // namespace blvr::vr
