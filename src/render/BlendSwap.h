#pragma once

namespace blvr::render {

// While the interface is drawn for its layer (vr/HudLayer.h), the blend
// states the renderer sets are swapped for ones that leave a right alpha in
// the frame (render/LayerBlend.h). The renderer sets them on the device's
// immediate context, whose OMSetBlendState is replaced at the first use.

// From here on, every blend state set on `deviceContext` (an
// ID3D11DeviceContext) by the calling thread is swapped - the one bound now
// first.
void BeginLayerBlend(void* deviceContext);

// Ends it and binds the state the renderer last asked for. Nothing when none
// was begun.
void EndLayerBlend();

}  // namespace blvr::render
