#pragma once

#include "core/SpanStats.h"
#include "core/Types.h"
#include "render/GpuSpan.h"

namespace blvr::vr {

// [Debug] FrameTimes: how long a tick's steps take, kept by the director
// (vr/Director.cpp) and written to the log every five seconds.
struct TickTimes {
	SpanStats wait, render[3], submit, whole;
	// Inside a render: running what was queued before it (its present
	// skipped), and the render's own frame.
	SpanStats drain[3], frame[3];
	render::GpuStats card;  // the graphics card's time for a tick's renders (render/GpuSpan.h)
	UInt64 frequency = 0;
	UInt32 lastReport = 0;
};

// The performance counter, in its own ticks (TickTimes::frequency a second).
UInt64 TickClock();

// Writes the times to the log when five seconds have passed since the last
// time, with the compositor's own figures for the last frame where the
// runtime has them, and starts counting anew.
void ReportTimesIfDue(TickTimes& times);

}  // namespace blvr::vr
