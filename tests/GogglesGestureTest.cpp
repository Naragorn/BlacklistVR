// The goggles switched by hand (vr/GogglesGesture.h).

#include <cmath>
#include <cstdio>

#include "vr/GogglesGesture.h"

using namespace blvr;
using namespace blvr::vr;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

GogglesInput At(float ahead, float up, UInt32 now, float side = 0.0f) {
	GogglesInput in;
	in.known = true;
	in.handFree = true;
	in.hand = {ahead, side, up};
	in.nowMs = now;
	return in;
}

// The hand held at the forehead from `from` for `ms`, a step every 20 ms.
bool Hold(GogglesGesture& g, UInt32 from, UInt32 ms, float up = 0.08f) {
	bool any = false;
	for (UInt32 t = from; t <= from + ms; t += 20) {
		any = g.Step(At(0.10f, up, t)) || any;
	}
	return any;
}

void Frame() {
	std::printf("The hand in the head's frame\n");
	Pose head;
	head.position = {0.0f, 1.6f, 0.0f};
	HandFromHead h = HandFromHeadOf(head, {0.02f, 1.65f, -0.1f});
	Check(Near(h.ahead, 0.1f) && Near(h.side, 0.02f) && Near(h.up, 0.05f), "looking ahead (-z): ahead, to the right, up");
	// Turned a quarter to the left: ahead is -x, right is -z, back +x.
	head.right = {0.0f, 0.0f, -1.0f};
	head.back = {1.0f, 0.0f, 0.0f};
	h = HandFromHeadOf(head, {-0.1f, 1.55f, 0.0f});
	Check(Near(h.ahead, 0.1f) && Near(h.side, 0.0f) && Near(h.up, -0.05f), "turned: the head's own frame");
	Pose pivot;
	pivot.position = {0.0f, 1.6f, 0.0f};
	h = HandFromEyesOf(pivot, {0.0f, 1.6f + 0.046f + 0.05f, -(0.087f + 0.1f)}, 1.0f);
	Check(Near(h.ahead, 0.1f) && Near(h.up, 0.05f), "from the runtime's head joint: from the eyes, over and ahead of it");
	h = HandFromEyesOf(pivot, {0.0f, 1.6f + 0.092f, -0.174f}, 2.0f);
	Check(Near(h.ahead, 0.0f) && Near(h.up, 0.0f), "scaled with the body");
	h = HandFromEyesOf(pivot, {0.0f, 1.6f + 0.046f, -0.087f}, 0.0f);
	Check(Near(h.ahead, 0.0f) && Near(h.up, 0.0f), "no scale given: the reference size");
}

void Pulled() {
	std::printf("Held at the forehead, pulled down\n");
	GogglesGesture g;
	Check(!Hold(g, 1000, 260), "held there a quarter second: nothing yet");
	Check(!g.Step(At(0.10f, 0.02f, 1300)), "half way down: not yet");
	Check(g.Step(At(0.10f, -0.05f, 1360)), "12 cm down within half a second: the goggles' button");
	Check(g.Step(At(0.10f, -0.05f, 1420)), "held down a moment");
	Check(!g.Step(At(0.10f, -0.05f, 1470)), "and let go after a tenth of a second");
	Check(!Hold(g, 1500, 400), "held there again at once: nothing, a pause after a press");
	Check(!g.Step(At(0.10f, -0.05f, 1920)), "and no pull in the pause");
	Check(!Hold(g, 2400, 260), "after the pause: held again");
	Check(g.Step(At(0.10f, -0.06f, 2720)), "pulled again: pressed again");
}

void NotPulled() {
	std::printf("What is no pull\n");
	GogglesGesture g;
	Check(!g.Step(At(0.10f, 0.12f, 1000)) && !g.Step(At(0.10f, 0.06f, 1040)) && !g.Step(At(0.10f, -0.05f, 1080)),
	      "a hand that sweeps past the face (from the top of the head): not held there, nothing");
	GogglesGesture slow;
	Hold(slow, 1000, 260);
	bool any = false;
	float up = 0.08f;
	for (UInt32 t = 1280; t <= 2600; t += 40) {
		up -= 0.004f;  // 10 cm a second
		any = slow.Step(At(0.10f, up, t)) || any;
	}
	Check(!any, "a hand that sinks slowly, 13 cm in 1.3 s: no pull");
	GogglesGesture away;
	Hold(away, 1000, 260);
	Check(!away.Step(At(0.40f, 0.08f, 1300)), "the hand goes ahead, out of the place");
	Check(!away.Step(At(0.40f, -0.06f, 2100)), "pulled down long after it left: nothing");
	GogglesGesture wide;
	bool wideAny = false;
	for (UInt32 t = 1000; t <= 1400; t += 20) {
		wideAny = wide.Step(At(0.10f, 0.08f, t, 0.2f)) || wideAny;
	}
	Check(!wideAny && !wide.Step(At(0.10f, -0.05f, 1420, 0.2f)), "a hand beside the head, not before the eyes: nothing");
	GogglesGesture low;
	bool lowAny = false;
	for (UInt32 t = 1000; t <= 1400; t += 20) {
		lowAny = low.Step(At(0.10f, -0.2f, t)) || lowAny;
	}
	Check(!lowAny && !low.Step(At(0.10f, -0.35f, 1420)), "a hand at the chin and lower: nothing");
}

void Lost() {
	std::printf("Without the hand\n");
	GogglesGesture g;
	Hold(g, 1000, 260);
	GogglesInput lost = At(0.10f, 0.08f, 1280);
	lost.known = false;
	Check(!g.Step(lost), "tracking lost: nothing");
	Check(!g.Step(At(0.10f, -0.05f, 1300)), "and the hold begins anew: a pull at once is none");
	GogglesGesture busy;
	Hold(busy, 1000, 260);
	GogglesInput holding = At(0.10f, -0.05f, 1300);
	holding.handFree = false;
	Check(!busy.Step(holding), "the hand holds something (the long gun's foregrip): nothing");
}

void Missed() {
	std::printf("What came to nothing\n");
	GogglesGesture g;
	GogglesMiss miss;
	Hold(g, 1000, 260);
	Check(!g.TakeMiss(miss), "held in the place: nothing noted");
	g.Step(At(0.10f, 0.04f, 1300));
	g.Step(At(0.60f, 0.04f, 1400));
	g.Step(At(0.60f, 0.04f, 2200));
	Check(g.TakeMiss(miss) && miss.note == GogglesNote::NoPull && Near(miss.down, 0.04f), "held, 4 cm down and away: noted, with how far down");
	Check(!g.TakeMiss(miss), "once");
	GogglesGesture n;
	for (UInt32 t = 1000; t <= 1500; t += 20) {
		n.Step(At(0.38f, 0.08f, t));
	}
	Check(n.TakeMiss(miss) && miss.note == GogglesNote::NotThere && Near(miss.hand.ahead, 0.38f), "near the place for 0.4 s, not in it: noted, with where");
	for (UInt32 t = 1520; t <= 2500; t += 20) {
		n.Step(At(0.38f, 0.08f, t));
	}
	Check(!n.TakeMiss(miss), "and not again while the hand stays");
	GogglesGesture atGun;
	for (UInt32 t = 1000; t <= 1500; t += 20) {
		atGun.Step(At(0.60f, -0.30f, t));
	}
	Check(!atGun.TakeMiss(miss), "a hand at the gun, far from the eyes: nothing noted");
}

}  // namespace

int main() {
	Frame();
	Pulled();
	NotPulled();
	Lost();
	Missed();
	std::printf(g_failed == 0 ? "all passed\n" : "%d FAILED\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
