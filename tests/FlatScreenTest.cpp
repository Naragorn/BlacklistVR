// Checks the screen in the room that shows pictures which are not the world
// (vr/FlatScreen.h): what part of the frame it shows, how large it is, where
// it stands.

#include <cmath>
#include <cstdio>

#include "vr/FlatScreen.h"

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

bool Near(float a, float b, float within = 1e-4f) { return std::fabs(a - b) <= within; }

void TestCrop() {
	std::printf("The part of the frame the screen shows\n");
	// A frame of the stage's own shape: all of it.
	EyeBounds all = StagePart(1920, 1080, 16.0f / 9.0f);
	Check(Near(all.uMin, 0.0f) && Near(all.uMax, 1.0f) && Near(all.vMin, 0.0f) && Near(all.vMax, 1.0f), "16:9 in 16:9: the whole frame");
	// A frame as wide as high: the stage is the middle band, 9/16 of the height.
	const EyeBounds band = StagePart(2000, 2000, 16.0f / 9.0f);
	Check(Near(band.uMin, 0.0f) && Near(band.uMax, 1.0f), "a narrower frame: the whole width");
	Check(Near(band.vMin, (1.0f - 0.5625f) * 0.5f) && Near(band.vMax, 1.0f - (1.0f - 0.5625f) * 0.5f), "and the middle band of its height");
	// A frame twice as wide as the stage: the middle half of the width.
	const EyeBounds pillar = StagePart(3840, 1080, 16.0f / 9.0f);
	Check(Near(pillar.uMin, 0.25f) && Near(pillar.uMax, 0.75f) && Near(pillar.vMin, 0.0f) && Near(pillar.vMax, 1.0f),
	      "a wider frame: the middle of its width, the whole height");
	all = StagePart(0, 1080, 16.0f / 9.0f);
	Check(Near(all.uMax, 1.0f) && Near(all.vMax, 1.0f) && Near(all.uMin, 0.0f), "no frame: the whole of whatever there is");
	all = StagePart(1920, 1080, 0.0f);
	Check(Near(all.vMin, 0.0f) && Near(all.vMax, 1.0f), "no shape is taken as 16:9");
}

void TestSize() {
	std::printf("The screen's width\n");
	HudPlane plane;
	plane.distance = 2.0f;
	plane.widthDegrees = 90.0f;
	Check(Near(ScreenWidthMetres(plane), 4.0f), "90 degrees wide at 2 m is 4 m");
	plane.widthDegrees = 53.130102f;
	Check(Near(ScreenWidthMetres(plane), 2.0f, 1e-3f), "53 degrees at 2 m is 2 m");
	plane.distance = 0.0f;
	Check(Near(ScreenWidthMetres(plane), 2.0f * kNearestHud * 0.5f, 1e-3f), "no distance is the nearest allowed");
}

void TestPlace() {
	std::printf("Where the screen stands\n");
	HudPlane plane;
	plane.distance = 2.0f;
	// Against the head: straight ahead, facing back.
	const Pose ahead = ScreenAtHead(plane);
	Check(Near(ahead.position.x, 0.0f) && Near(ahead.position.y, 0.0f) && Near(ahead.position.z, -2.0f), "against the head: 2 m ahead");
	Check(Near(ahead.back.z, 1.0f) && Near(ahead.right.x, 1.0f), "upright, facing the viewer");

	// In the room, for a reference that looks along -z from (1, 1.2, 3).
	const Pose inRoom = ScreenInRoom(plane, 0.0f, Vec3{1.0f, 1.2f, 3.0f});
	Check(Near(inRoom.position.x, 1.0f) && Near(inRoom.position.y, 1.2f) && Near(inRoom.position.z, 1.0f), "in the room: 2 m ahead of the reference, at its height");
	// A reference turned a quarter to the left looks along -x.
	const Pose turned = ScreenInRoom(plane, 1.5707963f, Vec3{0.0f, 1.2f, 0.0f});
	Check(Near(turned.position.x, -2.0f, 1e-3f) && Near(turned.position.z, 0.0f, 1e-3f), "a reference turned left: the screen is to the room's left");
	Check(Near(turned.back.x, 1.0f, 1e-3f) && Near(turned.back.z, 0.0f, 1e-3f), "and faces back at the reference");

	plane.lowerDegrees = 26.565051f;  // tan: 0.5
	const Pose lowered = ScreenInRoom(plane, 0.0f, Vec3{0.0f, 1.2f, 0.0f});
	Check(Near(lowered.position.y, 0.2f, 1e-3f), "a lowered plane: its middle 1 m below the reference at 2 m");
}

}  // namespace

void TestWhatIsShown() {
	std::printf("Eyes or screen\n");
	Check(WhatToShow(1, true, true, true) == Showing::Screen, "a scene covers the game, the screen is wanted and there, straight ahead known: the screen");
	Check(WhatToShow(1, false, true, true) == Showing::Eyes, "nothing covers the game: the eyes' pictures");
	Check(WhatToShow(0, true, true, true) == Showing::Eyes, "the setting off: the eyes' pictures");
	Check(WhatToShow(2, true, true, true) == Showing::Eyes, "the plane inside the eyes' pictures chosen: the eyes' pictures");
	Check(WhatToShow(1, true, false, true) == Showing::Eyes, "the runtime has no overlays: the eyes' pictures");
	Check(WhatToShow(1, true, true, false) == Showing::Eyes, "no reference yet: the eyes' pictures");

	std::printf("The stage's part in pixels\n");
	HudRect rect = StageRect(4326, 3368, 16.0f / 9.0f);
	Check(rect.x == 0 && rect.width == 4326 && rect.height == 2433 && rect.y == 467, "a frame narrower than the stage: the band in its middle");
	rect = StageRect(3440, 1440, 16.0f / 9.0f);
	Check(rect.y == 0 && rect.height == 1440 && rect.width == 2560 && rect.x == 440, "a wider one: the pillar in its middle");
	rect = StageRect(1920, 1080, 16.0f / 9.0f);
	Check(rect.x == 0 && rect.y == 0 && rect.width == 1920 && rect.height == 1080, "the stage's own shape: all of it");
	rect = StageRect(0, 1080, 16.0f / 9.0f);
	Check(rect.width == 0 && rect.height == 0, "no frame: nothing");
}

int main() {
	TestWhatIsShown();
	TestCrop();
	TestSize();
	TestPlace();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
