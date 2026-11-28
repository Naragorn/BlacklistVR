#pragma once

#include "core/Types.h"

namespace blvr::render {

// The graphics card's time for a span of the game's rendering - a tick's two
// eyes - measured with the card's own clock: a timestamp query where the
// span's commands begin and one where they end, both inside a "disjoint"
// query that says whether the clock was disturbed meanwhile (Direct3D 11,
// D3D11_QUERY_TIMESTAMP and D3D11_QUERY_TIMESTAMP_DISJOINT).
//
// What it measures: from when the card comes to the span's first command to
// when it has done the last. That is the card's work where the card is what
// the tick waits for. Where the game hands its commands over more slowly than
// the card does them, the card idles in between and the number is the time of
// the handing over: it is then an upper bound for the card's work, no more.
// What the headset's compositor does afterwards is not in it. It needs no VR
// runtime, so the harness's stand-in headset can measure with it.
//
// This header is the reckoning (tests/GpuSpanTest.cpp); render/GpuTimer.cpp
// asks the card.

// The time between two timestamps. False - and `milliseconds` untouched - for
// a disturbed span, a frequency of nothing, or stamps the wrong way round.
inline bool SpanMilliseconds(UInt64 begin, UInt64 end, UInt64 frequency, bool disjoint, float& milliseconds) {
	if (disjoint || frequency == 0 || end < begin) {
		return false;
	}
	milliseconds = static_cast<float>(static_cast<double>(end - begin) * 1000.0 / static_cast<double>(frequency));
	return true;
}

struct GpuStats {
	UInt32 count = 0;
	float sum = 0.0f;
	float worst = 0.0f;

	void Add(float milliseconds) {
		++count;
		sum += milliseconds;
		if (milliseconds > worst) {
			worst = milliseconds;
		}
	}
	float Mean() const { return count != 0 ? sum / static_cast<float>(count) : 0.0f; }
	void Reset() { *this = GpuStats{}; }
};

}  // namespace blvr::render
