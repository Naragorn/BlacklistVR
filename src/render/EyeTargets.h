#pragma once

#include "core/Types.h"

namespace blvr::render {

// The two textures the headset's compositor gets: copies of the game's
// finished frame, one an eye, the size and format of the game's back buffer.
// Direct3D 11; created at the first capture and again when the back buffer
// changes.

// Copies the swap chain's back buffer into the eye's texture. Call where the
// game is about to present. False when there is no back buffer or the
// texture could not be made (the log says why, once).
bool CaptureEye(int eye, void* swapChain);

// The eye's ID3D11Texture2D, or nullptr before its first capture.
void* EyeTexture(int eye);

// The size of the eye textures; false before the first capture.
bool EyeTextureSize(UInt32& width, UInt32& height);

// The picture for the screen in the room (vr/FlatScreen.h): a copy of the
// swap chain's back buffer in a texture the runtime's compositor, another
// process, can open. Answers its DXGI share handle, or null. The copy is
// handed to the graphics card at once, as a shared texture has to be.
void* CaptureScreen(void* swapChain);

// The size of that picture; false before the first.
bool ScreenTextureSize(UInt32& width, UInt32& height);

// A small black texture of the swap chain's device: what the eyes get while
// the screen is shown. Null when it cannot be made.
void* BlackTexture(void* swapChain);

// As DumpEye, of the screen's picture.
bool DumpScreen(const char* path, UInt32 x, UInt32 y, UInt32 width, UInt32 height);

// Writes a rectangle of the eye's texture (pixels; held inside the texture)
// as a 24-bit bitmap. For evidence, not for every frame: it reads the
// texture back from the graphics card.
bool DumpEye(int eye, const char* path, UInt32 x, UInt32 y, UInt32 width, UInt32 height);

}  // namespace blvr::render
