#pragma once

#include "core/Types.h"

namespace blvr::render {

// Direct3D 11 textures handed about as plain pointers (ID3D11Texture2D), for
// the code that takes pictures to another runtime's textures
// (vr/RuntimeChasm.cpp).

struct TextureFacts {
	UInt32 width = 0, height = 0;
	UInt32 format = 0;   // DXGI_FORMAT
	UInt32 samples = 0;
};

// False for no texture.
bool FactsOf(void* texture, TextureFacts& out);

// A reference of the caller's own on a texture, and its end: a texture kept
// across ticks may be let go by who made it. Null: nothing.
void Hold(void* texture);
void LetGo(void* texture);

// The ID3D11Device the texture belongs to, not held: it lives as long as the
// texture does. Null for no texture.
void* DeviceOf(void* texture);

// Copies width x height pixels at (x, y) of `from` to the upper left corner
// of `to`, on their device's immediate context. Both of one device, one
// sample a pixel, formats of one family (Direct3D copies between a typeless
// format and its members), the rectangle inside both: the caller's to see to.
// False for a missing texture.
bool CopyPart(void* from, UInt32 x, UInt32 y, UInt32 width, UInt32 height, void* to);

}  // namespace blvr::render
