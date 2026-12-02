#pragma once

#include "core/Types.h"

namespace blvr::render {

// Writes an alpha of one over the whole of a texture and keeps its colours:
// for a picture that covers all it is shown on, handed to a runtime that
// reads its alpha as its coverage. A copy of the game's frame is such a
// picture - the frame's own alpha is whatever the game's blending left there
// (the OpenVR screen says the same with its "ignore the texture's alpha").
//
// `texture`: an ID3D11Texture2D that may be a render target, one sample a
// pixel. `writeFormat`: the DXGI_FORMAT to draw into it as - a typeless
// texture has none of its own (vr/ChasmSpace.h, WriteFormatOf).
//
// Drawn on the device's immediate context, whose state is put back as it was
// found. False where it could not be done; nothing is changed then.
bool MakeOpaque(void* texture, UInt32 writeFormat);

}  // namespace blvr::render
