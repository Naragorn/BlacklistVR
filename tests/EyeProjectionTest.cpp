// Checks how the eyes' own frustums become one centred frustum to render
// with and a rectangle of the picture for each eye (vr/EyeProjection.h). The
// expected values are worked out by hand in the comments.

#include <cmath>
#include <cstdio>

#include "vr/EyeProjection.h"

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

bool Near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) <= tolerance; }

using namespace blvr::vr;

// The stand-in runtime's Bigscreen Beyond (tools/mock-openvr/MockRuntime.h).
constexpr RawProjection kBeyondLeft{-1.1516f, 0.8250f, -1.1646f, 0.8165f};
constexpr RawProjection kBeyondRight{-0.8419f, 1.1417f, -1.1572f, 0.8309f};

void TestCovering() {
	std::printf("The frustum that covers both eyes\n");
	const CentredFrustum beyond = CoveringFrustum(kBeyondLeft, kBeyondRight);
	Check(Near(beyond.halfWidth, 1.1516f) && Near(beyond.halfHeight, 1.1646f),
	      "the widest reach sideways and the widest up or down, of either eye");
	const CentredFrustum swapped = CoveringFrustum(kBeyondRight, kBeyondLeft);
	Check(Near(swapped.halfWidth, 1.1516f) && Near(swapped.halfHeight, 1.1646f), "whichever eye is named first");
	// The upper edge decides when it reaches further than the lower.
	const CentredFrustum upper = CoveringFrustum({-0.5f, 0.6f, -0.7f, 0.9f}, {-0.4f, 0.3f, -0.2f, 0.1f});
	Check(Near(upper.halfWidth, 0.6f) && Near(upper.halfHeight, 0.9f), "the inner and the upper edge count as well");
	Check(Usable(beyond), "a frustum with width and height is usable");
	Check(!Usable({0.0f, 1.0f}) && !Usable({1.0f, 0.0f}), "one without width or without height is not");
}

void TestFit() {
	std::printf("Fitted to the frame\n");
	const CentredFrustum covering = CoveringFrustum(kBeyondLeft, kBeyondRight);
	// A frame of the frustum's own shape: nothing added.
	CentredFrustum fitted = FitToFrame(covering, 1.1516f / 1.1646f);
	Check(Near(fitted.halfWidth, 1.1516f) && Near(fitted.halfHeight, 1.1646f), "a frame of its own shape adds nothing");
	Check(Near(FovDegrees(fitted), 98.0607f, 0.01f), "2 atan(1.1516) = 98.06 degrees across");
	// A 16:9 frame: the height decides, 1.1646 * 16/9 = 2.0704 sideways.
	fitted = FitToFrame(covering, 16.0f / 9.0f);
	Check(Near(fitted.halfWidth, 2.0704f) && Near(fitted.halfHeight, 1.1646f), "a wider frame: the height decides, more to the sides");
	Check(Near(FovDegrees(fitted), 128.439f, 0.01f), "2 atan(2.0704) = 128.44 degrees across");
	// A frame twice as tall as wide: the width decides, 1.1516 / 0.5 = 2.3032 up and down.
	fitted = FitToFrame(covering, 0.5f);
	Check(Near(fitted.halfWidth, 1.1516f) && Near(fitted.halfHeight, 2.3032f), "a taller frame: the width decides, more above and below");

	fitted = FitToFrame({0.0f, 1.0f}, 2.0f);
	Check(Near(fitted.halfWidth, 1.0f) && Near(fitted.halfHeight, 0.5f) && Near(FovDegrees(fitted), 90.0f),
	      "no usable frustum: 90 degrees across, the height by the frame");
	fitted = FitToFrame(covering, 0.0f);
	Check(Near(fitted.halfWidth, 1.0f) && Near(fitted.halfHeight, 1.0f), "no frame shape: the plain frustum");
	fitted = FitToFrame(covering, -1.0f);
	Check(Near(fitted.halfWidth, 1.0f) && Near(fitted.halfHeight, 1.0f), "a negative shape likewise");
}

void TestBounds() {
	std::printf("An eye's rectangle\n");
	const CentredFrustum rendered = FitToFrame(CoveringFrustum(kBeyondLeft, kBeyondRight), 1.1516f / 1.1646f);
	// Left eye: u from (-1.1516 + 1.1516) / 2.3032 = 0 to (0.8250 + 1.1516) / 2.3032 = 0.85820
	//           v from (1.1646 - 0.8165) / 2.3292 = 0.14945 to (1.1646 + 1.1646) / 2.3292 = 1
	EyeBounds b = BoundsOfEye(rendered, kBeyondLeft);
	Check(Near(b.uMin, 0.0f) && Near(b.uMax, 0.85820f), "the left eye's picture starts at the left edge and ends short of the right");
	Check(Near(b.vMin, 0.14945f) && Near(b.vMax, 1.0f), "the upper edge is the value named bottom; v runs downwards");
	// Right eye: u from (-0.8419 + 1.1516) / 2.3032 = 0.13447 to (1.1417 + 1.1516) / 2.3032 = 0.99570
	//            v from (1.1646 - 0.8309) / 2.3292 = 0.14327 to (1.1646 + 1.1572) / 2.3292 = 0.99682
	b = BoundsOfEye(rendered, kBeyondRight);
	Check(Near(b.uMin, 0.13447f) && Near(b.uMax, 0.99570f), "the right eye's is further right");
	Check(Near(b.vMin, 0.14327f) && Near(b.vMax, 0.99682f), "and has its own height");

	// Both eyes see a point straight ahead of them at the same place of the
	// rendered frustum: the picture's middle. Its place in the eye's own
	// rectangle is where the eye's axis is: -left / (right - left).
	const float axisInLeft = (0.5f - BoundsOfEye(rendered, kBeyondLeft).uMin) /
	                         (BoundsOfEye(rendered, kBeyondLeft).uMax - BoundsOfEye(rendered, kBeyondLeft).uMin);
	Check(Near(axisInLeft, 1.1516f / (0.8250f + 1.1516f)), "the picture's middle is the eye's axis");

	// In a 16:9 frame the rectangle is narrower: (-1.1516 + 2.0704) / 4.1408 = 0.22189 to 0.69924.
	b = BoundsOfEye(FitToFrame(CoveringFrustum(kBeyondLeft, kBeyondRight), 16.0f / 9.0f), kBeyondLeft);
	Check(Near(b.uMin, 0.22189f) && Near(b.uMax, 0.69924f) && Near(b.vMin, 0.14945f) && Near(b.vMax, 1.0f),
	      "in a wider frame the rectangle is narrower, its height the same");

	b = BoundsOfEye({1.0f, 1.0f}, {-1.0f, 1.0f, -1.0f, 1.0f});
	Check(Near(b.uMin, 0.0f) && Near(b.vMin, 0.0f) && Near(b.uMax, 1.0f) && Near(b.vMax, 1.0f),
	      "an eye frustum equal to the rendered one is the whole picture");
	b = BoundsOfEye({1.0f, 1.0f}, {-2.0f, 3.0f, -4.0f, 5.0f});
	Check(Near(b.uMin, 0.0f) && Near(b.vMin, 0.0f) && Near(b.uMax, 1.0f) && Near(b.vMax, 1.0f),
	      "an eye frustum that reaches further ends at the picture's edges");
	b = BoundsOfEye({0.0f, 1.0f}, kBeyondLeft);
	Check(Near(b.uMin, 0.0f) && Near(b.uMax, 1.0f) && Near(b.vMin, 0.0f) && Near(b.vMax, 1.0f),
	      "no usable rendered frustum: the whole picture");
	b = BoundsOfEye(rendered, {0.3f, 0.3f, -1.0f, 1.0f});
	Check(Near(b.uMin, 0.0f) && Near(b.uMax, 1.0f), "an eye frustum without width: the whole picture");
	b = BoundsOfEye(rendered, {-1.0f, 1.0f, 0.2f, 0.2f});
	Check(Near(b.vMin, 0.0f) && Near(b.vMax, 1.0f), "one without height likewise");
}

bool Is(const PixelRect& r, UInt32 x, UInt32 y, UInt32 w, UInt32 h) {
	return r.x == x && r.y == y && r.width == w && r.height == h;
}

void TestPixels() {
	std::printf("The rectangle in pixels\n");
	Check(Is(ToPixels({0.0f, 0.0f, 1.0f, 1.0f}, 1920, 1080), 0, 0, 1920, 1080), "the whole picture");
	// 0.25 * 1000 = 250, 0.75 * 1000 = 750; 0.1 * 500 = 50, 0.5 * 500 = 250
	Check(Is(ToPixels({0.25f, 0.1f, 0.75f, 0.5f}, 1000, 500), 250, 50, 500, 200), "a part of it");
	// 0.2494 * 1000 = 249.4 -> 249; 0.7506 * 1000 = 750.6 -> 751
	Check(Is(ToPixels({0.2494f, 0.0f, 0.7506f, 1.0f}, 1000, 10), 249, 0, 502, 10), "edges are rounded to the nearest pixel");
	Check(Is(ToPixels({-1.0f, -1.0f, 2.0f, 2.0f}, 640, 480), 0, 0, 640, 480), "bounds outside the picture are held inside");
	Check(Is(ToPixels({0.5f, 0.5f, 0.5f, 0.5f}, 100, 100), 50, 50, 1, 1), "an empty rectangle is one pixel");
	Check(Is(ToPixels({1.0f, 1.0f, 1.0f, 1.0f}, 100, 100), 99, 99, 1, 1), "at the far corner too");
	Check(Is(ToPixels({0.8f, 0.9f, 0.2f, 0.1f}, 100, 100), 80, 90, 1, 1), "a rectangle the wrong way round is one pixel");
	Check(Is(ToPixels({0.0f, 0.0f, 1.0f, 1.0f}, 0, 100), 0, 0, 0, 0) && Is(ToPixels({0.0f, 0.0f, 1.0f, 1.0f}, 100, 0), 0, 0, 0, 0),
	      "a picture without size has no rectangle");
}

}  // namespace

int main() {
	TestCovering();
	TestFit();
	TestBounds();
	TestPixels();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
