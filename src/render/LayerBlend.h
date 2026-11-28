#pragma once

#include "core/Types.h"

namespace blvr::render {

// The interface's alpha on its layer (vr/HudLayer.h).
//
// The interface is drawn into a frame emptied to transparent, and the
// runtime lays that frame over the world: it needs to know how much of the
// world each pixel covers. Drawn as the game draws it, the frame's alpha
// says nothing - MEASURED: clear everywhere, also under the interface's
// letters (run win-hud-room-hub of 19:11) - because the game's blend rules
// are made for a frame whose alpha nobody reads.
//
// So while the interface is drawn, each blend rule the renderer sets is
// swapped for one with the same colours and an alpha that adds up to the
// cover (render/BlendSwap.h):
//   - a rule that lays its source over what is there (anything but the two
//     below): alpha = source + there * (1 - source) - the cover of both;
//   - one that adds light to what is there (the destination's factor is
//     one): the cover stays as it is - light covers nothing;
//   - one that replaces what is there (the destination's factor is zero):
//     alpha = source;
//   - no blending at all: the alpha the shader gives is written as it is.
// Whatever writes colours writes alpha too. A rule that writes no colour (a
// mask drawn into the stencil) is left alone.
// With these the frame holds colour times cover and the cover - what the
// runtime takes as a premultiplied picture (vr/OpenVRTypes.h,
// kOverlayFlagIsPremultiplied).
//
// The numbers are Direct3D 11's (d3d11.h: D3D11_BLEND, D3D11_BLEND_OP,
// D3D11_COLOR_WRITE_ENABLE).
//
// Pure; tests/LayerBlendTest.cpp.

constexpr int kBlendZero = 1;         // D3D11_BLEND_ZERO
constexpr int kBlendOne = 2;          // D3D11_BLEND_ONE
constexpr int kBlendSrcAlpha = 5;     // D3D11_BLEND_SRC_ALPHA
constexpr int kBlendInvSrcAlpha = 6;  // D3D11_BLEND_INV_SRC_ALPHA
constexpr int kBlendOpAdd = 1;        // D3D11_BLEND_OP_ADD
constexpr UInt8 kWriteColours = 7;    // D3D11_COLOR_WRITE_ENABLE_RED | GREEN | BLUE
constexpr UInt8 kWriteAlpha = 8;      // D3D11_COLOR_WRITE_ENABLE_ALPHA

// One render target's blend rule (D3D11_RENDER_TARGET_BLEND_DESC).
struct BlendRule {
	bool enable = false;
	int source = kBlendOne, destination = kBlendZero, operation = kBlendOpAdd;
	int sourceAlpha = kBlendOne, destinationAlpha = kBlendZero, operationAlpha = kBlendOpAdd;
	UInt8 writeMask = 0x0F;
};

inline bool Same(const BlendRule& a, const BlendRule& b) {
	return a.enable == b.enable && a.source == b.source && a.destination == b.destination && a.operation == b.operation &&
	       a.sourceAlpha == b.sourceAlpha && a.destinationAlpha == b.destinationAlpha &&
	       a.operationAlpha == b.operationAlpha && a.writeMask == b.writeMask;
}

inline BlendRule ForLayer(const BlendRule& found) {
	BlendRule rule = found;
	if ((found.writeMask & kWriteColours) == 0) {
		return rule;
	}
	rule.writeMask = static_cast<UInt8>(found.writeMask | kWriteAlpha);
	if (!found.enable) {
		return rule;
	}
	rule.operationAlpha = kBlendOpAdd;
	if (found.destination == kBlendOne) {
		rule.sourceAlpha = kBlendZero;
		rule.destinationAlpha = kBlendOne;
	} else if (found.destination == kBlendZero) {
		rule.sourceAlpha = kBlendOne;
		rule.destinationAlpha = kBlendZero;
	} else {
		rule.sourceAlpha = kBlendOne;
		rule.destinationAlpha = kBlendInvSrcAlpha;
	}
	return rule;
}

}  // namespace blvr::render
