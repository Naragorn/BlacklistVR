#pragma once

#include <cmath>

#include "core/Types.h"

namespace blvr::vr {

// How the eyes are rendered, and which part of a rendered picture is an
// eye's own.
//
// A headset's eye frustum is lopsided: it reaches further outwards than
// towards the nose, and further down than up. The game is rendered with a
// frustum that is centred - it has to be: with one that is off centre the
// game's lighting comes out wrong (measured, docs/engine.md "An eye's
// frustum"). So both eyes are rendered with the same centred frustum, the
// smallest that covers both eyes' own, and only the rectangle that is the
// eye's goes to the compositor (the texture bounds of Submit).
//
// The pixels outside the rectangle are the price: 37 % more than the eye's
// own for the Bigscreen Beyond, 7 % for the Pimax Dream Air (the stand-in
// runtime's values for the two).
//
// Pure; tests/EyeProjectionTest.cpp.

// An eye's frustum as IVRSystem::GetProjectionRaw gives it: the tangents of
// the angles from the view axis. left is negative and right positive. The
// vertical pair is named backwards (Valve's own ComposeProjection puts
// "bottom" at the upper edge; OBVR confirmed it in a headset,
// docs/vr-modding/rendering-and-stereo.md there): `top` is negative and
// belongs to the lower edge, `bottom` positive and to the upper.
struct RawProjection {
	float left = -1.0f, right = 1.0f, top = -1.0f, bottom = 1.0f;
};

// A centred frustum: the tangents of its half angles.
struct CentredFrustum {
	float halfWidth = 1.0f, halfHeight = 1.0f;
};

inline float Larger(float a, float b) { return a > b ? a : b; }

// A frustum with no width or no height is not one.
inline bool Usable(const CentredFrustum& frustum) { return frustum.halfWidth > 1e-4f && frustum.halfHeight > 1e-4f; }

// The smallest centred frustum that covers both eyes' own.
inline CentredFrustum CoveringFrustum(const RawProjection& left, const RawProjection& right) {
	CentredFrustum covering;
	covering.halfWidth = Larger(Larger(std::fabs(left.left), std::fabs(left.right)),
	                            Larger(std::fabs(right.left), std::fabs(right.right)));
	covering.halfHeight = Larger(Larger(std::fabs(left.top), std::fabs(left.bottom)),
	                             Larger(std::fabs(right.top), std::fabs(right.bottom)));
	return covering;
}

// The frustum the engine renders into a frame of this shape so that
// `covering` is inside it: the engine takes a horizontal field of view and
// derives the vertical one from the frame's shape (docs/engine.md "The
// camera scene"). In a frame made for the headset (vr/EyeFrame.h) nothing is
// added; in any other, one direction gets more than it needs.
// widthOverHeight: the frame's width times its pixel aspect, over its height.
// Without a usable frustum or shape: 90 degrees across.
inline CentredFrustum FitToFrame(const CentredFrustum& covering, float widthOverHeight) {
	if (!(widthOverHeight > 1e-4f)) {
		return CentredFrustum{};
	}
	if (!Usable(covering)) {
		return CentredFrustum{1.0f, 1.0f / widthOverHeight};
	}
	CentredFrustum rendered;
	rendered.halfWidth = Larger(covering.halfWidth, covering.halfHeight * widthOverHeight);
	rendered.halfHeight = rendered.halfWidth / widthOverHeight;
	return rendered;
}

// The horizontal field of view of a centred frustum, degrees - what the
// engine's camera takes.
inline float FovDegrees(const CentredFrustum& frustum) {
	return 2.0f * std::atan(frustum.halfWidth) * 57.29577951308232f;
}

// A rectangle in a picture, 0..1, v from the top - the texture bounds of
// IVRCompositor::Submit.
struct EyeBounds {
	float uMin = 0.0f, vMin = 0.0f, uMax = 1.0f, vMax = 1.0f;
};

inline float Clamp01(float value) { return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value); }

// The eye's own frustum as a rectangle in the picture rendered with
// `rendered`. Where the rendered frustum does not reach as far as the eye's,
// the rectangle ends at the picture's edge. Without a usable frustum, or an
// eye frustum with no width or height: the whole picture.
inline EyeBounds BoundsOfEye(const CentredFrustum& rendered, const RawProjection& eye) {
	if (!Usable(rendered) || !(eye.right - eye.left > 1e-4f) || !(eye.bottom - eye.top > 1e-4f)) {
		return EyeBounds{};
	}
	EyeBounds bounds;
	bounds.uMin = Clamp01((eye.left + rendered.halfWidth) / (2.0f * rendered.halfWidth));
	bounds.uMax = Clamp01((eye.right + rendered.halfWidth) / (2.0f * rendered.halfWidth));
	// raw.bottom is the upper edge, raw.top the lower; v runs downwards.
	bounds.vMin = Clamp01((rendered.halfHeight - eye.bottom) / (2.0f * rendered.halfHeight));
	bounds.vMax = Clamp01((rendered.halfHeight - eye.top) / (2.0f * rendered.halfHeight));
	return bounds;
}

// The same rectangle in pixels of a width x height picture: rounded to the
// nearest pixel, inside the picture, at least one pixel each way.
struct PixelRect {
	UInt32 x = 0, y = 0, width = 0, height = 0;
};

inline PixelRect ToPixels(const EyeBounds& bounds, UInt32 width, UInt32 height) {
	PixelRect rect;
	if (width == 0 || height == 0) {
		return rect;
	}
	const auto edge = [](float fraction, UInt32 size) {
		const float pixel = Clamp01(fraction) * static_cast<float>(size) + 0.5f;
		const UInt32 rounded = static_cast<UInt32>(pixel);
		return rounded > size ? size : rounded;
	};
	UInt32 x0 = edge(bounds.uMin, width), x1 = edge(bounds.uMax, width);
	UInt32 y0 = edge(bounds.vMin, height), y1 = edge(bounds.vMax, height);
	if (x0 >= width) {
		x0 = width - 1;
	}
	if (y0 >= height) {
		y0 = height - 1;
	}
	if (x1 <= x0) {
		x1 = x0 + 1;
	}
	if (y1 <= y0) {
		y1 = y0 + 1;
	}
	rect.x = x0;
	rect.y = y0;
	rect.width = x1 - x0;
	rect.height = y1 - y0;
	return rect;
}

}  // namespace blvr::vr
