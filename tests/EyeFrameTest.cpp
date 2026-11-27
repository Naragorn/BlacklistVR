// Checks the size the game renders at in VR (vr/EyeFrame.h).

#include <cstdio>

#include "vr/EyeFrame.h"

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

using namespace blvr::vr;

bool Is(FrameSize size, UInt32 width, UInt32 height) { return size.width == width && size.height == height; }

void TestSize() {
	std::printf("Eye frame size\n");
	Check(Is(EyeFrameSize(2568, 2568, 1.0f), 2568, 2568), "the Beyond at scale 1");
	Check(Is(EyeFrameSize(4036, 3376, 1.0f), 4036, 3376), "the Dream Air at scale 1");
	Check(Is(EyeFrameSize(2568, 2568, 0.5f), 1284, 1284), "half scale halves each side");
	Check(Is(EyeFrameSize(4036, 3376, 0.75f), 3026, 2532), "sides are rounded and made even (3027 -> 3026)");
	Check(Is(EyeFrameSize(2569, 2567, 1.0f), 2568, 2566), "odd sides become even");
	Check(Is(EyeFrameSize(2568, 2568, 0.0f), 2568, 2568), "a scale of zero is taken as 1");
	Check(Is(EyeFrameSize(2568, 2568, -2.0f), 2568, 2568), "a negative scale is taken as 1");
	Check(Is(EyeFrameSize(0, 2568, 1.0f), 0, 0) && Is(EyeFrameSize(2568, 0, 1.0f), 0, 0), "no recommended size: no frame size");
}

void TestLimits() {
	std::printf("Limits\n");
	// 4036 x 5 = 20180 is past 16384: both sides shrink by 16384 / 20180.
	//   width 16384, height 3376 * 5 * 0.811893 = 13704.76 -> 13704 (even)
	Check(Is(EyeFrameSize(4036, 3376, 5.0f), 16384, 13704), "too large: held at the largest side, the shape kept");
	// 2568 x 0.05 = 128.4 is under 256: both sides grow to 256.
	Check(Is(EyeFrameSize(2568, 2568, 0.05f), 256, 256), "too small: held at the smallest side");
	// 4036 x 0.07 = 282.5, 3376 x 0.07 = 236.3 (under 256): scaled by 256 / 236.32.
	//   width 282.52 * 1.08328 = 306.05 -> 306, height 256
	Check(Is(EyeFrameSize(4036, 3376, 0.07f), 306, 256), "the smaller side decides, the shape kept");
}

}  // namespace

int main() {
	TestSize();
	TestLimits();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
