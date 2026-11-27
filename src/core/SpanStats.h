#pragma once

#include "core/Types.h"

namespace blvr {

// How long a step of the frame takes, over a reporting period: the count,
// the mean and the worst. A VR frame has about 11 ms for everything, and one
// long frame is a stutter in the headset, so the mean alone says too little.
//
// Fed with clock ticks (QueryPerformanceCounter), read out in milliseconds.
// Pure; tests/SpanStatsTest.cpp.
struct SpanStats {
	UInt64 total = 0;
	UInt64 worst = 0;
	UInt32 count = 0;

	void Add(UInt64 ticks) {
		total += ticks;
		if (ticks > worst) {
			worst = ticks;
		}
		++count;
	}

	void Reset() { *this = SpanStats{}; }

	double MeanMs(UInt64 ticksPerSecond) const {
		return count != 0 && ticksPerSecond != 0
			? static_cast<double>(total) * 1000.0 / (static_cast<double>(ticksPerSecond) * count)
			: 0.0;
	}

	double WorstMs(UInt64 ticksPerSecond) const {
		return ticksPerSecond != 0 ? static_cast<double>(worst) * 1000.0 / static_cast<double>(ticksPerSecond) : 0.0;
	}
};

}  // namespace blvr
