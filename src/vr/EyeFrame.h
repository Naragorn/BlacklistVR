#pragma once

#include "core/Types.h"
#include "vr/EyeProjection.h"

namespace blvr::vr {

// The size the game renders at while VR runs.
//
// Both eyes are rendered with one centred frustum that covers both eyes' own
// (vr/EyeProjection.h), so the frame has that frustum's shape, at the pixel
// density the headset asks for: its recommended eye width spread over an
// eye's own frustum. The eye's rectangle in the frame then has the
// recommended size, and nothing is rendered that no eye sees in one
// direction only.
//
// Pure; tests/EyeFrameTest.cpp.

// Direct3D 11's largest texture side.
constexpr UInt32 kMaxFrameSide = 16384;
// Below this a picture is no use and the game's interface breaks.
constexpr UInt32 kMinFrameSide = 256;

struct FrameSize {
	UInt32 width = 0;
	UInt32 height = 0;
};

// eyeWidth: the width the headset recommends for an eye's picture.
// scale: 1 is that density; each side is multiplied by it (0.5 is a quarter
// of the pixels); zero or less is taken as 1. Sides are made even - the game
// halves them for some of its buffers - and held between kMinFrameSide and
// kMaxFrameSide with the shape kept. A headset that recommends nothing, or
// whose frustums have no width or height, gives no size.
inline FrameSize HeadsetFrameSize(const RawProjection& left, const RawProjection& right, UInt32 eyeWidth, float scale) {
	FrameSize size;
	const CentredFrustum covering = CoveringFrustum(left, right);
	// An eye's own width, the mean of the two.
	const float ownWidth = ((left.right - left.left) + (right.right - right.left)) * 0.5f;
	if (eyeWidth == 0 || !(ownWidth > 1e-4f) || !Usable(covering)) {
		return size;
	}
	if (!(scale > 0.0f)) {
		scale = 1.0f;
	}
	// Pixels to the unit of tangent.
	const double density = static_cast<double>(eyeWidth) / ownWidth * scale;
	double width = 2.0 * covering.halfWidth * density;
	double height = 2.0 * covering.halfHeight * density;
	const double larger = width > height ? width : height;
	const double smaller = width > height ? height : width;
	if (larger > kMaxFrameSide) {
		width *= kMaxFrameSide / larger;
		height *= kMaxFrameSide / larger;
	} else if (smaller < kMinFrameSide) {
		width *= kMinFrameSide / smaller;
		height *= kMinFrameSide / smaller;
	}
	const auto even = [](double side) {
		UInt32 rounded = static_cast<UInt32>(side + 0.5) & ~1u;
		return rounded > kMaxFrameSide ? kMaxFrameSide : (rounded < 2 ? 2u : rounded);
	};
	size.width = even(width);
	size.height = even(height);
	return size;
}

// A resolution the game asks its render device for (SetRes).
struct ResolutionRequest {
	SInt32 width = 0;
	SInt32 height = 0;
	SInt32 mode = 0;
};

// What a request becomes while VR runs: the headset's frame in a window,
// whatever was asked for - the saved settings', the menu's or "as it is"
// (-1) is not the eyes' size, and an exclusive fullscreen mode of that size
// does not exist. Without a frame size the request stays as it is.
inline ResolutionRequest ForHeadset(const ResolutionRequest& asked, const FrameSize& frame, SInt32 windowedMode) {
	if (frame.width == 0 || frame.height == 0) {
		return asked;
	}
	return {static_cast<SInt32>(frame.width), static_cast<SInt32>(frame.height), windowedMode};
}

// The game checks a size before it uses it and, for a window, may put one
// it derives from the desktop in its place. Whether the size asked for is
// put back after that check: a real size, and still a window after it.
inline bool KeepAskedSize(SInt32 askedWidth, SInt32 askedHeight, SInt32 modeAfterCheck, SInt32 windowedMode) {
	return askedWidth > 0 && askedHeight > 0 && modeAfterCheck == windowedMode;
}

}  // namespace blvr::vr
