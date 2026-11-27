#pragma once

namespace blvr::render {

// What the game is told a present did.
//
// The game asks the swap chain whether its window can be seen: a present
// with DXGI_PRESENT_TEST at the end of a tick (0x016035A0), answered with
// DXGI_STATUS_OCCLUDED when it cannot. From then on it presents every frame
// as a test - `swapChain->Present(interval, occluded ? TEST : 0)`
// (0x016035E0) - until a test answers S_OK again: nothing is shown, and
// nothing reaches whoever takes the picture at the present.
// Measured 2026-11-27 (run win-first-light, the game on a desktop that is
// not on a screen): 10927 of 10928 presents from 0x01603614 were tests.
//
// With a headset the picture is seen whatever happens to the window - behind
// another window, minimised, on a desktop of its own. So while the headset
// shows the frames, "occluded" is not passed on: the game keeps presenting.
// Every other answer, errors among them, stays what it is.
//
// Pure; tests/PresentPolicyTest.cpp.

constexpr long kPresentOk = 0;                  // S_OK
constexpr long kPresentOccluded = 0x087A0001L;  // DXGI_STATUS_OCCLUDED

inline long PresentAnswer(long real, bool headsetShowsTheFrames) {
	return headsetShowsTheFrames && real == kPresentOccluded ? kPresentOk : real;
}

}  // namespace blvr::render
