// Checks the frame step timing statistics (core/SpanStats.h).

#include <cmath>
#include <cstdio>

#include "core/SpanStats.h"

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

bool Near(double a, double b) { return std::fabs(a - b) < 1e-9; }

void TestStats() {
	std::printf("Span statistics\n");
	blvr::SpanStats stats;
	Check(stats.count == 0 && Near(stats.MeanMs(1000), 0.0) && Near(stats.WorstMs(1000), 0.0), "empty: no mean, no worst");

	// A clock of 10000 ticks a second: 10 ticks are a millisecond.
	stats.Add(20);
	stats.Add(40);
	stats.Add(30);
	Check(stats.count == 3, "three spans counted");
	Check(Near(stats.MeanMs(10000), 3.0), "the mean of 2, 4 and 3 ms");
	Check(Near(stats.WorstMs(10000), 4.0), "the worst is the longest");

	Check(Near(stats.MeanMs(0), 0.0) && Near(stats.WorstMs(0), 0.0), "no clock: zero, no division by zero");

	stats.Reset();
	Check(stats.count == 0 && stats.total == 0 && stats.worst == 0, "reset: empty again");
	stats.Add(5);
	Check(Near(stats.WorstMs(10000), 0.5) && Near(stats.MeanMs(10000), 0.5), "a new period starts from the next span");
}

}  // namespace

int main() {
	TestStats();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
