#pragma once

#include <cmath>

#include "core/Types.h"

namespace blvr::vr {

// The plugin's own reticle: a dot fixed to the head, shown where the game's
// reticle cannot be - the head looks past the edge of the interface's stage
// in the room (vr/HudLayer.h). A shot still goes where the head looks
// (vr/GazeAim.h), and without it there would be nothing to aim with.
//
// A small square picture, four bytes a pixel (red, green, blue, alpha, not
// premultiplied): a light dot with a dark rim, so that it shows on a bright
// and on a dark ground; clear outside.
//
// Pure; tests/HudLayerTest.cpp.

constexpr UInt32 kReticleDotSide = 32;
// How large it is seen, degrees across the whole picture; the dot itself is
// under half of that.
constexpr float kReticleDotDegrees = 0.9f;

// How much of a pixel at this distance from the picture's middle (pixels) the
// dot's light middle and its dark rim cover, 0 to 1 each.
inline float DotCover(float distance, float radius) {
	const float cover = radius + 0.5f - distance;
	return cover <= 0.0f ? 0.0f : cover >= 1.0f ? 1.0f : cover;
}

// Fills `out` (side * side * 4 bytes).
inline void FillReticleDot(UInt8* out, UInt32 side) {
	const float middle = (static_cast<float>(side) - 1.0f) * 0.5f;
	const float light = static_cast<float>(side) * 0.16f;
	const float rim = static_cast<float>(side) * 0.26f;
	for (UInt32 y = 0; y < side; ++y) {
		for (UInt32 x = 0; x < side; ++x) {
			const float dx = static_cast<float>(x) - middle, dy = static_cast<float>(y) - middle;
			const float distance = std::sqrt(dx * dx + dy * dy);
			const float inLight = DotCover(distance, light);
			const float inRim = DotCover(distance, rim);
			UInt8* pixel = out + (y * side + x) * 4;
			const UInt8 shade = static_cast<UInt8>(inLight * 255.0f + 0.5f);
			pixel[0] = pixel[1] = pixel[2] = shade;
			pixel[3] = static_cast<UInt8>(inRim * 230.0f + 0.5f);
		}
	}
}

// How wide the dot's picture is at a distance, metres.
inline float ReticleDotWidth(float distance) {
	return 2.0f * distance * std::tan(kReticleDotDegrees * 0.5f * 3.14159265358979f / 180.0f);
}

}  // namespace blvr::vr
