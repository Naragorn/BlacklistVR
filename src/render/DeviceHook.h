#pragma once

#include "core/Types.h"

namespace blvr::render {

// Catches the game's Direct3D 11 device and swap chain as the game creates
// them (its one d3d11 import, D3D11CreateDeviceAndSwapChain) and counts the
// frames it presents. DirectX 11 executable only; a no-op on the DirectX 9
// one, with a line in the log.
void InstallDeviceHook();

// Frames presented since the start (IDXGISwapChain::Present calls).
UInt32 PresentedFrames();

}  // namespace blvr::render
