// Checks the frame tape of the reconnaissance probes (probe/FrameTape.h).

#include <cstdio>

#include "probe/FrameTape.h"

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

using namespace blvr::probe;

FrameTape g_tape;  // static: the tape is too large for a test's stack

TapeEvent Event(UInt32 kind, UInt32 a) {
	TapeEvent event;
	event.kind = kind;
	event.a = a;
	return event;
}

void TestLifecycle() {
	std::printf("Lifecycle\n");
	Check(g_tape.GetState() == FrameTape::State::Idle && g_tape.Count() == 0, "idle and empty at first");

	g_tape.Add(Event(1, 1));
	Check(g_tape.Count() == 0, "an idle tape takes no event");
	Check(!g_tape.EndFrame(), "a frame end on an idle tape is nothing");

	g_tape.Start(2);
	Check(g_tape.GetState() == FrameTape::State::Recording, "recording after Start");
	g_tape.Add(Event(1, 10));
	g_tape.Add(Event(2, 20));
	Check(!g_tape.EndFrame() && g_tape.GetState() == FrameTape::State::Recording, "the first of two frames ends: still recording");
	g_tape.Add(Event(3, 30));
	Check(g_tape.EndFrame() && g_tape.GetState() == FrameTape::State::Done, "the last frame ends: done");
	Check(g_tape.Count() == 3 && g_tape.Event(0).a == 10 && g_tape.Event(2).kind == 3, "the events in order");

	g_tape.Add(Event(4, 40));
	Check(g_tape.Count() == 3, "a done tape takes no event");
	Check(!g_tape.EndFrame(), "a frame end on a done tape is nothing");

	g_tape.Clear();
	Check(g_tape.GetState() == FrameTape::State::Idle && g_tape.Count() == 0, "cleared: idle and empty");

	g_tape.Start(0);
	Check(g_tape.GetState() == FrameTape::State::Idle, "a recording of no frames does not start");
}

void TestOverflow() {
	std::printf("Overflow\n");
	g_tape.Start(1);
	for (UInt32 i = 0; i < kTapeEvents + 5; ++i) {
		g_tape.Add(Event(0, i));
	}
	Check(g_tape.Count() == kTapeEvents && g_tape.Dropped() == 5, "events past the end are counted as dropped");
	Check(g_tape.Event(kTapeEvents - 1).a == kTapeEvents - 1, "the last event that fit is kept");
	g_tape.EndFrame();
	g_tape.Clear();
	g_tape.Start(1);
	Check(g_tape.Dropped() == 0 && g_tape.Count() == 0, "a new recording starts empty");
}

}  // namespace

int main() {
	TestLifecycle();
	TestOverflow();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
