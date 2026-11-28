// Checks the reckoning of the graphics card's time for a span of rendering
// (render/GpuSpan.h): two timestamps into milliseconds, and the running
// mean and worst of such spans.

#include <cmath>
#include <cstdio>

#include "render/GpuSpan.h"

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

void TestSpan() {
	std::printf("Two timestamps as a time\n");
	float ms = -1.0f;
	Check(SpanMilliseconds(1000, 1500, 100000, false, ms) && Near(ms, 5.0f), "500 ticks at 100000 a second are 5 ms");
	Check(SpanMilliseconds(7, 7, 1000, false, ms) && Near(ms, 0.0f), "the same stamp twice: no time");
	ms = -1.0f;
	Check(!SpanMilliseconds(1000, 1500, 100000, true, ms) && Near(ms, -1.0f), "a span the card says was disturbed is no measurement");
	Check(!SpanMilliseconds(1000, 1500, 0, false, ms), "no frequency: no measurement");
	Check(!SpanMilliseconds(1500, 1000, 100000, false, ms), "an end before the beginning: no measurement");
	Check(SpanMilliseconds(0xFFFFFFFF00000000ull, 0xFFFFFFFF00989680ull, 10000000, false, ms) && Near(ms, 1000.0f),
	      "large stamps keep their difference");
}

void TestStats() {
	std::printf("Mean and worst\n");
	GpuStats stats;
	Check(stats.count == 0 && Near(stats.Mean(), 0.0f) && Near(stats.worst, 0.0f), "nothing measured: nothing to say");
	stats.Add(4.0f);
	stats.Add(8.0f);
	stats.Add(6.0f);
	Check(stats.count == 3 && Near(stats.Mean(), 6.0f) && Near(stats.worst, 8.0f), "three spans: their mean and the longest");
	stats.Reset();
	Check(stats.count == 0 && Near(stats.Mean(), 0.0f) && Near(stats.worst, 0.0f), "a reset begins anew");
}

}  // namespace

int main() {
	TestSpan();
	TestStats();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
