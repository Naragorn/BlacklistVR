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

// What to do when the frame the device has after a request is not the one
// asked for. Another plugin may have the last word on a request: the Fusion
// Fix puts the player's saved window mode and size in place of whatever the
// session's FIRST request says, and makes a borderless frame the monitor's
// size whenever one is asked for (read in its Window.ixx; MEASURED: a session
// beside it ran in exclusive fullscreen at 2560x1440, each eye a third of the
// headset's pixels - the play test of 20:41).
//   - the first time: ask the same again - what replaces only the first
//     request lets the second through;
//   - still another frame, and what was asked was not a window: ask for the
//     same size as a window, and keep to windows for the session;
//   - otherwise leave it: nothing more to try.
enum class AskAgain : UInt8 { No, Same, AsWindow };

inline AskAgain AfterRequest(const ResolutionRequest& asked, const ResolutionRequest& got, UInt32 timesAsked,
                             SInt32 windowedMode) {
	if (got.width == asked.width && got.height == asked.height && got.mode == asked.mode) {
		return AskAgain::No;
	}
	if (timesAsked <= 1) {
		return AskAgain::Same;
	}
	return timesAsked == 2 && asked.mode != windowedMode ? AskAgain::AsWindow : AskAgain::No;
}

}  // namespace blvr::vr
