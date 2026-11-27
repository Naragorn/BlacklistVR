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

// eyeInHead: the eye's pose in the head (IVRSystem::GetEyeToHeadTransform).
// Without a picture or a frustum: an empty rectangle. A plane larger than the
// picture is made smaller with its shape kept; one that would leave the
// picture is moved back into it.
inline HudRect PlaceHud(const HudPlane& plane, const CentredFrustum& rendered, UInt32 frameWidth, UInt32 frameHeight,
                        const Pose& eyeInHead) {
	HudRect rect;
	if (frameWidth == 0 || frameHeight == 0 || !Usable(rendered)) {
		return rect;
	}
	const float distance = plane.distance > kNearestHud ? plane.distance : kNearestHud;
	const float aspect = plane.aspect > 1e-3f ? plane.aspect : 16.0f / 9.0f;
	const float toRadians = 3.14159265358979f / 180.0f;
	const float halfWidthMetres = distance * std::tan(Clamp(plane.widthDegrees, 1.0f, 178.0f) * 0.5f * toRadians);
	const float downMetres = distance * std::tan(Clamp(plane.lowerDegrees, -89.0f, 89.0f) * toRadians);

	// The plane's middle as the eye sees it: from the head's axes (x right, y
	// up, z back) into the eye's.
	const Vec3 fromEye = Vec3{0.0f, -downMetres, -distance} - eyeInHead.position;
	const auto dot = [](Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	const float depth = -dot(fromEye, eyeInHead.back);
	if (!(depth > 1e-3f)) {
		return rect;
	}
	const float centreX = dot(fromEye, eyeInHead.right) / depth;
	const float centreY = dot(fromEye, eyeInHead.up) / depth;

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

// The rectangle the game's interface viewport gets (D3DRenderer::RenderHUD,
// game/Sites.h HudViewport) so that the interface's stage is the plane
// `stage` describes.
//
// The game lays its 16:9 stage out in the middle of the viewport it is given,
// as large as fits: across the whole width of a viewport that is narrower
// than 16:9, over the whole height of a wider one (seen 2026-11-27: the
// start screen and the Paladin's hints in 2986x3020 and 4326x3368 frames).
// A viewport of the frame's own shape keeps that layout as it is, only
// smaller: it is made as wide - or as high - as the stage shall be.
inline HudRect PlaceHudViewport(const HudPlane& stage, const CentredFrustum& rendered, UInt32 frameWidth,
                                UInt32 frameHeight, const Pose& eyeInHead) {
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
	return PlaceHud(viewport, rendered, frameWidth, frameHeight, eyeInHead);
}

}  // namespace blvr::vr
