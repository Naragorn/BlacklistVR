#include "render/BlendSwap.h"

#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d11.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "render/LayerBlend.h"

namespace blvr::render {
namespace {

// ID3D11DeviceContext::OMSetBlendState: entry 35 of the context's virtual
// table, by the order of d3d11.h (three of IUnknown, four of
// ID3D11DeviceChild, then the context's own from VSSetConstantBuffers at 7).
// Cross-checked: RSSetViewports comes out as 44 by the same count, and the
// game calls it at +B0h (0x01604460).
constexpr UInt32 kSetBlendStateSlot = 35;

using SetBlendStateFn = void(__stdcall*)(ID3D11DeviceContext*, ID3D11BlendState*, const FLOAT*, UINT);
SetBlendStateFn g_setBlendState = nullptr;
bool g_hookTried = false;

bool g_swapping = false;
ID3D11DeviceContext* g_context = nullptr;
DWORD g_thread = 0;
// What the renderer last asked for while swapping, to bind again at the end.
ID3D11BlendState* g_asked = nullptr;
FLOAT g_factor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
UINT g_sampleMask = 0xFFFFFFFFu;

// Every blend state the interface was found to use, and what it is swapped
// for (null: itself - its rule needs no change).
struct Swap {
	D3D11_BLEND_DESC found;
	ID3D11BlendState* swapped;
};
constexpr UInt32 kSwaps = 64;
Swap g_swaps[kSwaps];
UInt32 g_swapCount = 0;
UInt32 g_swapNext = 0;  // where the next one goes once the list is full
// The rules already said in the log.
constexpr UInt32 kRulesSaid = 16;
BlendRule g_said[kRulesSaid];
UInt32 g_saidCount = 0;

// One log line for every rule the interface is found to use, the first time.
void SayOnce(const BlendRule& was, const BlendRule& rule, bool swapped) {
	for (UInt32 i = 0; i < g_saidCount; ++i) {
		if (Same(g_said[i], was)) {
			return;
		}
	}
	if (g_saidCount == kRulesSaid) {
		return;
	}
	g_said[g_saidCount++] = was;
	BLVR_LOG("Layer: a blend rule of the interface's - blend %d, colours %d %d %d, alpha %d %d %d, written %02X - %s%d %d %d, "
	         "written %02X",
	         was.enable, was.source, was.destination, was.operation, was.sourceAlpha, was.destinationAlpha,
	         was.operationAlpha, was.writeMask, swapped ? "swapped for alpha " : "kept: alpha ", rule.sourceAlpha,
	         rule.destinationAlpha, rule.operationAlpha, rule.writeMask);
}

BlendRule RuleOf(const D3D11_RENDER_TARGET_BLEND_DESC& target) {
	BlendRule rule;
	rule.enable = target.BlendEnable != FALSE;
	rule.source = target.SrcBlend;
	rule.destination = target.DestBlend;
	rule.operation = target.BlendOp;
	rule.sourceAlpha = target.SrcBlendAlpha;
	rule.destinationAlpha = target.DestBlendAlpha;
	rule.operationAlpha = target.BlendOpAlpha;
	rule.writeMask = target.RenderTargetWriteMask;
	return rule;
}

// The state to bind in place of `state`. Null (the default: no blending,
// everything written) and a rule that needs no change stay themselves.
ID3D11BlendState* Swapped(ID3D11BlendState* state) {
	if (state == nullptr) {
		return nullptr;
	}
	D3D11_BLEND_DESC found = {};
	state->GetDesc(&found);
	for (UInt32 i = 0; i < g_swapCount; ++i) {
		if (std::memcmp(&g_swaps[i].found, &found, sizeof(found)) == 0) {
			return g_swaps[i].swapped != nullptr ? g_swaps[i].swapped : state;
		}
	}
	const BlendRule was = RuleOf(found.RenderTarget[0]);
	const BlendRule rule = ForLayer(was);
	ID3D11BlendState* swapped = nullptr;
	if (!Same(rule, was)) {
		D3D11_BLEND_DESC changed = found;
		changed.RenderTarget[0].SrcBlendAlpha = static_cast<D3D11_BLEND>(rule.sourceAlpha);
		changed.RenderTarget[0].DestBlendAlpha = static_cast<D3D11_BLEND>(rule.destinationAlpha);
		changed.RenderTarget[0].BlendOpAlpha = static_cast<D3D11_BLEND_OP>(rule.operationAlpha);
		changed.RenderTarget[0].RenderTargetWriteMask = rule.writeMask;
		ID3D11Device* device = nullptr;
		state->GetDevice(&device);
		if (device != nullptr) {
			if (FAILED(device->CreateBlendState(&changed, &swapped))) {
				swapped = nullptr;
			}
			device->Release();
		}
	}
	SayOnce(was, rule, swapped != nullptr);
	// Kept for the next time the state is set; the oldest gives way once the
	// list is full (what is bound keeps itself alive).
	Swap& slot = g_swaps[g_swapCount < kSwaps ? g_swapCount++ : g_swapNext++ % kSwaps];
	if (slot.swapped != nullptr) {
		slot.swapped->Release();
	}
	slot.found = found;
	slot.swapped = swapped;
	return swapped != nullptr ? swapped : state;
}

void Remember(ID3D11BlendState* state, const FLOAT* factor, UINT sampleMask) {
	if (state != nullptr) {
		state->AddRef();
	}
	if (g_asked != nullptr) {
		g_asked->Release();
	}
	g_asked = state;
	for (int i = 0; i < 4; ++i) {
		g_factor[i] = factor != nullptr ? factor[i] : 1.0f;
	}
	g_sampleMask = sampleMask;
}

void __stdcall SetBlendStateHook(ID3D11DeviceContext* context, ID3D11BlendState* state, const FLOAT* factor, UINT sampleMask) {
	if (!g_swapping || context != g_context || GetCurrentThreadId() != g_thread) {
		g_setBlendState(context, state, factor, sampleMask);
		return;
	}
	Remember(state, factor, sampleMask);
	g_setBlendState(context, Swapped(state), factor, sampleMask);
}

}  // namespace

void BeginLayerBlend(void* deviceContext) {
	auto* context = static_cast<ID3D11DeviceContext*>(deviceContext);
	if (context == nullptr) {
		return;
	}
	if (!g_hookTried) {
		g_hookTried = true;
		if (!mem::ReplaceVtableSlot("OMSetBlendState", *reinterpret_cast<UInt32*>(context), kSetBlendStateSlot,
		                            reinterpret_cast<void*>(&SetBlendStateHook), reinterpret_cast<void**>(&g_setBlendState))) {
			g_setBlendState = nullptr;
			BLVR_LOG("Layer: the device context's blend call is not reached - the interface's layer has no alpha of its own");
		}
	}
	if (g_setBlendState == nullptr || g_swapping) {
		return;
	}
	g_context = context;
	g_thread = GetCurrentThreadId();
	ID3D11BlendState* bound = nullptr;
	FLOAT factor[4] = {};
	UINT sampleMask = 0;
	context->OMGetBlendState(&bound, factor, &sampleMask);
	Remember(bound, factor, sampleMask);
	g_swapping = true;
	g_setBlendState(context, Swapped(bound), factor, sampleMask);
	if (bound != nullptr) {
		bound->Release();
	}
}

void EndLayerBlend() {
	if (!g_swapping) {
		return;
	}
	g_swapping = false;
	g_setBlendState(g_context, g_asked, g_factor, g_sampleMask);
	if (g_asked != nullptr) {
		g_asked->Release();
		g_asked = nullptr;
	}
}

}  // namespace blvr::render
