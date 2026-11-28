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

// The stand-in runtime's two headsets (tools/mock-openvr/MockRuntime.h).
constexpr RawProjection kBeyondLeft{-1.1516f, 0.8250f, -1.1646f, 0.8165f};
constexpr RawProjection kBeyondRight{-0.8419f, 1.1417f, -1.1572f, 0.8309f};
constexpr RawProjection kAirLeft{-1.4019f, 1.2131f, -1.0913f, 1.0913f};
constexpr RawProjection kAirRight{-1.2131f, 1.4019f, -1.0913f, 1.0913f};

void TestSize() {
	std::printf("The frame for a headset\n");
	// Beyond: an eye's own width is (1.9766 + 1.9836) / 2 = 1.9801, so
	//   2568 / 1.9801 = 1296.90 pixels to the unit of tangent;
	//   the covering frustum is 2 * 1.1516 = 2.3032 wide and 2 * 1.1646 = 2.3292 tall:
	//   2987.03 x 3020.75 -> 2986 x 3020 (even).
	Check(Is(HeadsetFrameSize(kBeyondLeft, kBeyondRight, 2568, 1.0f), 2986, 3020), "the Beyond at scale 1");
	// Dream Air: own width 2.6150, 4036 / 2.6150 = 1543.40;
	//   2.8038 x 2.1826 -> 4327.39 x 3368.63 -> 4326 x 3368.
	Check(Is(HeadsetFrameSize(kAirLeft, kAirRight, 4036, 1.0f), 4326, 3368), "the Dream Air at scale 1");
	Check(Is(HeadsetFrameSize(kBeyondRight, kBeyondLeft, 2568, 1.0f), 2986, 3020), "whichever eye is named first");
	// 1493.51 x 1510.37 -> 1494 x 1510
	Check(Is(HeadsetFrameSize(kBeyondLeft, kBeyondRight, 2568, 0.5f), 1494, 1510), "half scale halves each side");
	// 2240.27 x 2265.56 -> 2240 x 2266
	Check(Is(HeadsetFrameSize(kBeyondLeft, kBeyondRight, 2568, 0.75f), 2240, 2266), "sides are rounded and made even");
	Check(Is(HeadsetFrameSize(kBeyondLeft, kBeyondRight, 2568, 0.0f), 2986, 3020), "a scale of zero is taken as 1");
	Check(Is(HeadsetFrameSize(kBeyondLeft, kBeyondRight, 2568, -2.0f), 2986, 3020), "a negative scale is taken as 1");
	Check(Is(HeadsetFrameSize(kBeyondLeft, kBeyondRight, 0, 1.0f), 0, 0), "no recommended width: no frame size");
	Check(Is(HeadsetFrameSize({0.5f, 0.5f, -1.0f, 1.0f}, {-0.5f, -0.5f, -1.0f, 1.0f}, 2568, 1.0f), 0, 0),
	      "frustums without width: no frame size");
	Check(Is(HeadsetFrameSize({-1.0f, 1.0f, 0.0f, 0.0f}, {-1.0f, 1.0f, 0.0f, 0.0f}, 2568, 1.0f), 0, 0),
	      "frustums without height: no frame size");
}

void TestLimits() {
	std::printf("Limits\n");
	// Beyond at ten times: 29870 x 30207 is past 16384; both sides shrink by 16384 / 30207.5:
	//   16201.11 x 16384 -> 16200 x 16384.
	Check(Is(HeadsetFrameSize(kBeyondLeft, kBeyondRight, 2568, 10.0f), 16200, 16384),
	      "too large: held at the largest side, the shape kept");
	// Beyond at a twentieth: 149.35 x 151.04 is under 256; both sides grow by 256 / 149.35:
	//   256 x 258.89 -> 256 x 258.
	Check(Is(HeadsetFrameSize(kBeyondLeft, kBeyondRight, 2568, 0.05f), 256, 258), "too small: held at the smallest side");
	// Dream Air at a twentieth: 216.37 x 168.43; the height is the smaller: 328.86 x 256 -> 328 x 256.
	Check(Is(HeadsetFrameSize(kAirLeft, kAirRight, 4036, 0.05f), 328, 256), "the smaller side decides, the shape kept");
}

void TestRequests() {
	std::printf("Resolution requests\n");
	const FrameSize frame{2986, 3020};
	ResolutionRequest r = ForHeadset({1920, 1080, 1}, frame, 0);
	Check(r.width == 2986 && r.height == 3020 && r.mode == 0, "a fullscreen request becomes the headset's frame in a window");
	r = ForHeadset({-1, -1, -1}, frame, 0);
	Check(r.width == 2986 && r.height == 3020 && r.mode == 0, "so does a request to keep what there is");
	r = ForHeadset({1280, 720, 2}, FrameSize{}, 0);
	Check(r.width == 1280 && r.height == 720 && r.mode == 2, "without a frame size the request stays");
	r = ForHeadset({1280, 720, 2}, FrameSize{2986, 0}, 0);
	Check(r.width == 1280 && r.height == 720 && r.mode == 2, "a frame size with one side missing is none");
	r = ForHeadset({1280, 720, 2}, FrameSize{0, 3020}, 0);
	Check(r.width == 1280 && r.mode == 2, "whichever side");

	Check(KeepAskedSize(2986, 3020, 0, 0), "a window's size is put back after the game's check");
	Check(!KeepAskedSize(2986, 3020, 1, 0), "not when the check made it fullscreen");
	Check(!KeepAskedSize(2986, 3020, 2, 0), "nor borderless");
	Check(!KeepAskedSize(0, 3020, 0, 0) && !KeepAskedSize(2986, 0, 0, 0) && !KeepAskedSize(-1, -1, 0, 0),
	      "nor when no real size was asked for");

	std::printf("A frame that came out another than asked\n");
	const ResolutionRequest borderless{4326, 3368, 2}, window{4326, 3368, 0};
	Check(AfterRequest(borderless, {4326, 3368, 2}, 1, 0) == AskAgain::No, "the frame asked for: nothing more to ask");
	Check(AfterRequest(borderless, {2560, 1440, 1}, 1, 0) == AskAgain::Same,
	      "the player's saved fullscreen in its place, at the first request: the same again");
	Check(AfterRequest(borderless, {4326, 3368, 1}, 1, 0) == AskAgain::Same, "the right size in another mode is another frame too");
	Check(AfterRequest(borderless, {4326, 3367, 2}, 1, 0) == AskAgain::Same, "and so is a size one pixel off");
	Check(AfterRequest(borderless, {2560, 1440, 2}, 2, 0) == AskAgain::AsWindow,
	      "borderless made the monitor's size, asked twice: the same size as a window");
	Check(AfterRequest(window, {4326, 3368, 0}, 3, 0) == AskAgain::No, "the window comes out as asked: done");
	Check(AfterRequest(window, {2560, 1440, 0}, 2, 0) == AskAgain::No, "a window asked twice in vain: left - nothing more to try");
	Check(AfterRequest(window, {2560, 1440, 0}, 3, 0) == AskAgain::No && AfterRequest(borderless, {2560, 1440, 2}, 3, 0) == AskAgain::No,
	      "never a fourth time");
	Check(AfterRequest(window, {2228, 1253, 0}, 1, 0) == AskAgain::Same, "a window that came out smaller at the first request: the same again");
}

}  // namespace

int main() {
	TestSize();
	TestLimits();
	TestRequests();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
