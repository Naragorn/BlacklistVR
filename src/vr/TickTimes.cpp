#include "vr/TickTimes.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "render/EyeTargets.h"
#include "vr/Runtime.h"

namespace blvr::vr {

UInt64 TickClock() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return static_cast<UInt64>(now.QuadPart);
}

void ReportTimesIfDue(TickTimes& times) {
	const UInt32 now = GetTickCount();
	if (times.lastReport == 0) {
		times.lastReport = now;
	}
	if (now - times.lastReport < 5000) {
		return;
	}
	const UInt64 f = times.frequency;
	BLVR_LOG("Times: %u tick(s) in %u ms - mean / worst ms: wait %.2f / %.2f, the tick's renders %.2f / %.2f, "
	         "%.2f / %.2f, %.2f / %.2f, submit %.2f / %.2f, tick's VR part %.2f / %.2f",
	         times.whole.count, now - times.lastReport, times.wait.MeanMs(f), times.wait.WorstMs(f),
	         times.render[0].MeanMs(f), times.render[0].WorstMs(f), times.render[1].MeanMs(f),
	         times.render[1].WorstMs(f), times.render[2].MeanMs(f), times.render[2].WorstMs(f),
	         times.submit.MeanMs(f), times.submit.WorstMs(f), times.whole.MeanMs(f), times.whole.WorstMs(f));
	BLVR_LOG("Times: of the first render - what was queued before it %.2f ms, its own frame %.2f ms; of the second - %.2f "
	         "and %.2f ms (means; the rest of a render is the game's own work before it hands the frame on)",
	         times.drain[0].MeanMs(f), times.frame[0].MeanMs(f), times.drain[1].MeanMs(f), times.frame[1].MeanMs(f));
	if (times.card.count != 0) {
		UInt32 width = 0, height = 0;
		render::EyeTextureSize(width, height);
		BLVR_LOG("Times: the graphics card - from its first to its last command of a tick's renders %.2f / %.2f ms (mean / "
		         "worst of %u ticks, a %ux%u frame each render; its work at most, the compositor's not in it)",
		         times.card.Mean(), times.card.worst, times.card.count, width, height);
	}
	// The compositor's side of the same: what the graphics card needed for the
	// game's frame, and whether each frame was shown once. A frame shown more
	// than once is the compositor holding the game below the display's rate.
	openvr::CompositorFrameTiming timing;
	if (LastFrameTiming(timing)) {
		BLVR_LOG("Times: the compositor - the game's frame took the graphics card %.2f ms (%.2f before the submit, %.2f "
		         "after), the compositor's own %.2f ms; the frame was shown %u time(s), %u late, %u dropped, reprojection "
		         "flags %X; %.2f ms between the game's waits",
		         timing.totalRenderGpuMs, timing.preSubmitGpuMs, timing.postSubmitGpuMs, timing.compositorRenderGpuMs,
		         timing.numFramePresents, timing.numMisPresented, timing.numDroppedFrames, timing.reprojectionFlags,
		         timing.clientFrameIntervalMs);
	}
	times.wait.Reset();
	for (SpanStats& render : times.render) {
		render.Reset();
	}
	times.submit.Reset();
	times.whole.Reset();
	for (UInt32 i = 0; i < 3; ++i) {
		times.drain[i].Reset();
		times.frame[i].Reset();
	}
	times.card.Reset();
	times.lastReport = now;
}

}  // namespace blvr::vr
