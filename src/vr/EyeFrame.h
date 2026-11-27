#pragma once

#include "core/Types.h"

namespace blvr::vr {

// The size the game renders at while VR runs: the headset's recommended eye
// size times the player's scale, so an eye's picture has the eye's own shape
// (the interface keeps its proportions) and as many pixels as the headset
// asks for.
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

// scale: 1 is the recommended size; each side is multiplied by it (0.5 is a
// quarter of the pixels). Sides are made even - the game halves them for some
// of its buffers - and held between kMinFrameSide and kMaxFrameSide with the
// shape kept. A headset that recommends nothing gives no size.
inline FrameSize EyeFrameSize(UInt32 eyeWidth, UInt32 eyeHeight, float scale) {
	FrameSize size;
	if (eyeWidth == 0 || eyeHeight == 0) {
		return size;
	}
	if (!(scale > 0.0f)) {
		scale = 1.0f;
	}
	double width = static_cast<double>(eyeWidth) * scale;
	double height = static_cast<double>(eyeHeight) * scale;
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
		UInt32 rounded = static_cast<UInt32>(side + 0.5);
		rounded &= ~1u;
		return rounded > kMaxFrameSide ? kMaxFrameSide : (rounded < 2 ? 2u : rounded);
	};
	size.width = even(width);
	size.height = even(height);
	return size;
}

}  // namespace blvr::vr
