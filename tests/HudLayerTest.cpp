// Checks the decisions of the interface's layer in the room (vr/HudLayer.h)
// and the plugin's own reticle (vr/ReticleDot.h).

#include <cmath>
#include <cstdio>

#include "vr/HudLayer.h"
#include "vr/ReticleDot.h"

namespace {

using namespace blvr;
using namespace blvr::vr;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

void TestWay() {
	std::printf("Where the interface goes\n");
	HudState state;
	state.wanted = state.inRoom = state.layerReady = state.referenceKnown = true;
	Check(WayOf(state) == HudWay::InRoom, "wanted in the room, the layer there, straight ahead known: on the layer");
	state.inRoom = false;
	Check(WayOf(state) == HudWay::WithHead, "[VR] HudInRoom=0: on the plane that goes with the head");
	state.inRoom = true;
	state.layerReady = false;
	Check(WayOf(state) == HudWay::WithHead, "the runtime gave no layer, or refuses its pictures: with the head");
	state.layerReady = true;
	state.referenceKnown = false;
	Check(WayOf(state) == HudWay::WithHead, "no reference yet: with the head");
	state.referenceKnown = true;
	state.wanted = false;
	Check(WayOf(state) == HudWay::AsDrawn, "[VR] Hud=0: where the game draws it, whatever else is set");
}

void TestViewport() {
	std::printf("The interface's viewport for the layer\n");
	const float stage = 16.0f / 9.0f;
	HudRect rect = LayerViewport({0, 0, 2986, 3020}, false, 2986, 3020, stage);
	Check(rect.x == 0 && rect.y == 670 && rect.width == 2986 && rect.height == 1680,
	      "the whole frame, nobody before us: the stage's part of it - the game stretches its stage over its viewport");
	rect = LayerViewport({0, 670, 2986, 1679}, true, 2986, 3020, stage);
	Check(rect.y == 670 && rect.height == 1679, "a plugin has cut it to the stage: left as it is");
	rect = LayerViewport({0, 0, 2986, 3020}, true, 2986, 3020, stage);
	Check(rect.y == 0 && rect.height == 3020, "a plugin before us left the whole frame: it scales the stage itself - left");
	rect = LayerViewport({0, 670, 2986, 1679}, false, 2986, 3020, stage);
	Check(rect.y == 670 && rect.height == 1679, "a part of the frame with nobody before us: left - somebody set it");
	rect = LayerViewport({0, 0, 1920, 1080}, false, 1920, 1080, stage);
	Check(rect.x == 0 && rect.y == 0 && rect.width == 1920 && rect.height == 1080, "a frame of the stage's shape: all of it");
	rect = LayerViewport({0, 0, 0, 0}, false, 0, 0, stage);
	Check(rect.width == 0 && rect.height == 0, "no frame: nothing");
}

void TestPictureShape() {
	std::printf("What the layer's picture is\n");
	const float stage = 16.0f / 9.0f;
	LayerPicture picture = PictureFor(HudShape::Stage, 2986, 3020, stage);
	Check(picture.part.x == 0 && picture.part.y == 670 && picture.part.width == 2986 && picture.part.height == 1680 &&
	          picture.widthFactor == 1.0f,
	      "the stage's shape: the stage's part of the frame, as wide as the stage");
	picture = PictureFor(HudShape::Frame, 2986, 3020, stage);
	Check(picture.part.x == 0 && picture.part.y == 0 && picture.part.width == 2986 && picture.part.height == 3020,
	      "the frame's shape: the whole frame - the HUD's panels lie out towards its edges");
	Check(picture.widthFactor == 1.0f, "a frame narrower than the stage: the stage goes across it, the layer is as wide");
	picture = PictureFor(HudShape::Frame, 3440, 1440, stage);
	Check(picture.part.width == 3440 && picture.part.height == 1440 && std::fabs(picture.widthFactor - 1.34375f) < 1e-5f,
	      "a wider one: the stage is its middle, the layer wider by the ratio of the shapes");
	float across = 0.0f, down = 0.0f;
	StageShare(HudShape::Stage, 2986, 3020, stage, across, down);
	Check(across == 1.0f && down == 1.0f, "the stage's shape: the picture is the stage");
	StageShare(HudShape::Frame, 2986, 3020, stage, across, down);
	Check(across == 1.0f && std::fabs(down - 0.55616f) < 1e-4f, "the frame's shape, a frame narrower than the stage: the stage is the middle 56 hundredths of its height");
	StageShare(HudShape::Frame, 3440, 1440, stage, across, down);
	Check(down == 1.0f && std::fabs(across - 0.74419f) < 1e-4f, "a wider frame: the middle 74 hundredths of its width");
	StageShare(HudShape::Frame, 1920, 1080, stage, across, down);
	Check(std::fabs(across - 1.0f) < 1e-5f && std::fabs(down - 1.0f) < 1e-5f, "a frame of the stage's shape: all of it");
	StageShare(HudShape::Frame, 0, 0, stage, across, down);
	Check(across == 1.0f && down == 1.0f, "no frame: taken as the stage");
	picture = PictureFor(HudShape::Frame, 0, 0, stage);
	Check(picture.part.width == 0 && picture.part.height == 0 && picture.widthFactor == 1.0f, "no frame: nothing");
}

void TestPicture() {
	std::printf("Which render gives the layer its picture\n");
	Check(GivesLayer(true, false), "the world was kept aside, none given this tick: this one");
	Check(!GivesLayer(true, true), "one was given this tick already: not again");
	Check(!GivesLayer(false, false), "the world was not kept - the frame holds world and interface: not this one");
	Check(!LayerStale(100, 100), "a picture this tick: fresh");
	Check(!LayerStale(101, 100), "the tick after it, before its own render: still shown");
	Check(LayerStale(102, 100), "a whole tick without a picture: the game draws no interface - stale");
	Check(!LayerStale(0, 0xFFFFFFFFu), "the tick counter wrapped round: the tick after the last is not stale");
}

void TestDot() {
	std::printf("The plugin's own reticle\n");
	UInt8 dot[kReticleDotSide * kReticleDotSide * 4];
	for (UInt8& b : dot) b = 0xEE;
	FillReticleDot(dot, kReticleDotSide);
	const auto at = [&dot](UInt32 x, UInt32 y) { return dot + (y * kReticleDotSide + x) * 4; };
	Check(at(0, 0)[3] == 0 && at(31, 0)[3] == 0 && at(0, 31)[3] == 0 && at(31, 31)[3] == 0, "clear in its corners");
	Check(at(0, 16)[3] == 0 && at(16, 0)[3] == 0, "and at the middle of its edges");
	Check(at(15, 15)[0] == 255 && at(16, 16)[1] == 255 && at(15, 16)[2] == 255 && at(16, 15)[3] == 230, "light in the middle, nearly opaque");
	Check(at(16, 9)[0] == 0 && at(16, 9)[3] == 230, "a dark rim round it");
	Check(at(15, 15)[0] == at(16, 16)[0] && at(15, 16)[3] == at(16, 15)[3] && at(9, 16)[3] == at(22, 15)[3], "the same to every side");
	Check(DotCover(0.0f, 5.0f) == 1.0f && DotCover(9.0f, 5.0f) == 0.0f && std::fabs(DotCover(5.0f, 5.0f) - 0.5f) < 1e-6f,
	      "a pixel on the edge is half covered: the edge is soft");
	Check(std::fabs(ReticleDotWidth(2.0f) - 0.031416f) < 1e-4f, "0.9 degrees across at 2 m: 31 mm");
	Check(std::fabs(ReticleDotWidth(4.0f) - 2.0f * ReticleDotWidth(2.0f)) < 1e-5f, "twice as wide twice as far: the same to the eye");
}

}  // namespace

int main() {
	TestWay();
	TestViewport();
	TestPictureShape();
	TestPicture();
	TestDot();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
