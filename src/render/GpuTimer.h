#pragma once

#include "core/Types.h"

namespace blvr::render {

// The graphics card's time for a span of rendering (render/GpuSpan.h has
// what is measured). Call on the thread that renders, with the game's
// IDXGISwapChain.
//
// Begin where the span's first command is about to be given, End after its
// last; the card answers some frames later, and Take hands out one finished
// span a call. A Begin while a span is open, or while every query set still
// waits for its answer, is left out - a tick not measured, never a wrong
// number.
void GpuSpanBegin(void* swapChain);
void GpuSpanEnd(void* swapChain);
bool GpuSpanTake(void* swapChain, float& milliseconds);

}  // namespace blvr::render
