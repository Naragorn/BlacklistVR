#pragma once

#include "core/Types.h"
#include "render/LayerStereo.h"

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

// That picture's ID3D11Texture2D itself, for a runtime that takes pictures
// on the game's own device (vr/RuntimeChasm.h); null before the first. Made
// anew when the back buffer changes: who keeps it holds it
// (render/TextureCopy.h, Hold).
void* ScreenTexture();

// A small black texture of the swap chain's device: what the eyes get while
// the screen is shown. Null when it cannot be made.
void* BlackTexture(void* swapChain);

// As DumpEye, of the screen's picture.
bool DumpScreen(const char* path, UInt32 x, UInt32 y, UInt32 width, UInt32 height);

// The interface on a layer of its own (vr/HudLayer.h).
//
// KeepWorld: called where the renderer is about to draw the interface into
// the frame an eye's render presents. The frame so far - the world - becomes
// the eye's picture, and the frame is emptied to transparent for the
// interface, with the renderer's blend states swapped from here on for ones
// that leave a right alpha (render/BlendSwap.h; ended with EndLayerBlend
// where the render presents). What the renderer draws into there is the swap chain's back
// buffer or a texture of its own of the same size and format; false, and
// nothing changed, when it is neither (the log says what, once).
bool KeepWorld(int eye, void* swapChain);

// Where that render presents: a rectangle (pixels) of what the interface was
// drawn into since KeepWorld, copied to a texture the runtime's compositor
// can open. Its DXGI share handle, or null.
void* CaptureLayer(void* swapChain, UInt32 x, UInt32 y, UInt32 width, UInt32 height);

// The same as a picture for each eye, side by side in a texture twice as
// wide: each half is the rectangle as it was drawn, with every move's
// rectangle (pixels of the rectangle) taken out and put where that eye sees
// it (render/LayerStereo.h).
void* CaptureLayerPair(void* swapChain, UInt32 x, UInt32 y, UInt32 width, UInt32 height, const LayerMove* moves,
                       UInt32 moveCount);

// The eye's picture put back into the frame: what the monitor then shows is
// the world, without the interface.
void RestoreFrame(int eye, void* swapChain);

// The size of the layer's picture; false before the first.
bool LayerTextureSize(UInt32& width, UInt32& height);

// The layer's picture's ID3D11Texture2D itself; as ScreenTexture.
void* LayerTexture();

// The layer's picture as a bitmap: its colours, or its alpha as a grey
// picture (white: opaque).
bool DumpLayer(const char* path, bool alpha);

// Writes a rectangle of the eye's texture (pixels; held inside the texture)
// as a 24-bit bitmap. For evidence, not for every frame: it reads the
// texture back from the graphics card.
bool DumpEye(int eye, const char* path, UInt32 x, UInt32 y, UInt32 width, UInt32 height);

}  // namespace blvr::render
