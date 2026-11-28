#pragma once

#include "core/Types.h"

namespace blvr::render {

// Catches the game's Direct3D 11 device and swap chain as the game creates
// them (its one d3d11 import, D3D11CreateDeviceAndSwapChain) and counts the
// frames it presents. DirectX 11 executable only; a no-op on the DirectX 9
// one, with a line in the log.
void InstallDeviceHook();

// Called at every Present before it is passed on, with the address the game
// called it from, that function's frame pointer (core/StackWalk.h) and
// whether it is a test (DXGI_PRESENT_TEST: the game's main thread asks once a
// frame whether the window is occluded, 0x016035A0, and shows nothing). One
// observer; nullptr for none.
using PresentObserver = void (*)(void* caller, UInt32 callerFrame, bool test);
void SetPresentObserver(PresentObserver observer);

// What the present handler wants done with a frame the game presents.
struct PresentDecision {
	bool skip = false;              // do not show it: Present returns S_OK without presenting
	bool overrideInterval = false;  // present with `interval` in place of the game's own sync interval
	UInt32 interval = 0;
};

// Called at every Present that shows a picture (not at the tests), after the
// observer, with the IDXGISwapChain. One handler; nullptr for none.
using PresentHandler = PresentDecision (*)(void* swapChain);
void SetPresentHandler(PresentHandler handler);

// How long the last present the handler let pass took, once for each: what
// showing a picture on the monitor held the game (render/MirrorPace.h).
// False when none passed since the last call.
bool TakePresentTime(float& milliseconds);

// Frames presented since the start: IDXGISwapChain::Present calls that show
// a picture, the tests not counted.
UInt32 PresentedFrames();

}  // namespace blvr::render
