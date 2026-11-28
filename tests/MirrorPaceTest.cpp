// Checks how many of the headset's pictures the monitor gets (render/MirrorPace.h).

#include <cstdio>

#include "render/MirrorPace.h"

namespace {

using namespace blvr;
using namespace blvr::render;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

UInt32 ShownOf(MirrorPace& pace, UInt32 ticks) {
	UInt32 shown = 0;
	for (UInt32 i = 0; i < ticks; ++i) {
		shown += MirrorShows(pace) ? 1 : 0;
	}
	return shown;
}

}  // namespace

int main() {
	std::printf("The monitor's share of the pictures\n");
	MirrorPace pace;
	Check(MirrorShows(pace) && MirrorShows(pace) && MirrorShows(pace), "nothing holds the game: every tick's picture");
	Check(!MirrorTook(pace, 0.4f) && !MirrorTook(pace, 3.0f) && pace.every == 1, "a present that returns at once, or just in time: nothing changes");
	Check(!MirrorTook(pace, 9.0f) && !MirrorTook(pace, 9.0f) && pace.every == 1, "held twice in a row: not yet");
	Check(!MirrorTook(pace, 0.5f) && pace.held == 0, "a quick one between: the count starts anew");
	Check(!MirrorTook(pace, 16.0f) && !MirrorTook(pace, 16.0f) && MirrorTook(pace, 16.0f) && pace.every == 2,
	      "held three times in a row: every second picture from now on");
	Check(ShownOf(pace, 10) == 5, "which is five of ten ticks");
	Check(!MirrorShows(pace) && MirrorShows(pace), "one skipped, one shown, in turn");
	Check(!MirrorTook(pace, 1.0f) && pace.every == 2, "it stays so when the presents are quick again - trying more would hold the headset");
	MirrorTook(pace, 8.0f);
	MirrorTook(pace, 8.0f);
	Check(MirrorTook(pace, 8.0f) && pace.every == 4 && ShownOf(pace, 16) == 4, "still held: every fourth");
	MirrorTook(pace, 8.0f);
	MirrorTook(pace, 8.0f);
	Check(MirrorTook(pace, 8.0f) && pace.every == 8, "and every eighth");
	Check(!MirrorTook(pace, 8.0f) && !MirrorTook(pace, 8.0f) && !MirrorTook(pace, 8.0f) && pace.every == 8,
	      "never fewer than that: the window still shows where the game is");
	MirrorPace odd;
	Check(!MirrorTook(odd, -1.0f) && odd.every == 1, "a time that makes no sense holds nothing");
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
