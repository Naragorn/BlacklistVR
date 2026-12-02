#include "render/OpaqueAlpha.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d11.h>

#include "core/Log.h"
#include "render/shaders/OpaqueAlphaPs.h"
#include "render/shaders/OpaqueAlphaVs.h"

namespace blvr::render {

namespace {

template <typename T>
void Drop(T*& object) {
	if (object != nullptr) {
		object->Release();
		object = nullptr;
	}
}

// What the draw is made with, built once for a device. The shaders are
// compiled ahead (render/shaders/OpaqueAlpha.hlsl).
struct Tools {
	ID3D11Device* device = nullptr;  // not held: what was made of it holds it
	ID3D11VertexShader* vertex = nullptr;
	ID3D11PixelShader* pixel = nullptr;
	ID3D11BlendState* alphaOnly = nullptr;
};
Tools g_tools;

// False for a device the tools could not be made on - said once, not tried
// again for that device.
bool EnsureTools(ID3D11Device* device) {
	if (g_tools.device == device) {
		return g_tools.alphaOnly != nullptr;
	}
	Drop(g_tools.vertex);
	Drop(g_tools.pixel);
	Drop(g_tools.alphaOnly);
	g_tools.device = device;
	D3D11_BLEND_DESC blend = {};
	blend.RenderTarget[0].BlendEnable = FALSE;
	blend.RenderTarget[0].SrcBlend = blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	blend.RenderTarget[0].DestBlend = blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
	blend.RenderTarget[0].BlendOp = blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALPHA;
	const bool made = SUCCEEDED(device->CreateVertexShader(kOpaqueAlphaVs, sizeof(kOpaqueAlphaVs), nullptr, &g_tools.vertex)) &&
	                  SUCCEEDED(device->CreatePixelShader(kOpaqueAlphaPs, sizeof(kOpaqueAlphaPs), nullptr, &g_tools.pixel)) &&
	                  SUCCEEDED(device->CreateBlendState(&blend, &g_tools.alphaOnly));
	if (!made) {
		Drop(g_tools.vertex);
		Drop(g_tools.pixel);
		Drop(g_tools.alphaOnly);
		BLVR_LOG("Render: the shaders that write a picture's alpha could not be made on the game's device");
	}
	return made;
}

// One shader stage's program with the class instances it was set with.
template <typename Shader>
struct Stage {
	Shader* shader = nullptr;
	ID3D11ClassInstance* instances[256] = {};
	UINT count = 256;

	void Release() {
		Drop(shader);
		for (UINT i = 0; i < count; ++i) {
			Drop(instances[i]);
		}
	}
};

// The part of the context's state the draw changes, taken before it and put
// back after it. (Unordered access views bound with the render targets are
// not among it: the game binds none where it presents a frame - not
// measured, read from no source.)
struct Saved {
	ID3D11RenderTargetView* targets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
	ID3D11DepthStencilView* depth = nullptr;
	ID3D11BlendState* blend = nullptr;
	FLOAT blendFactor[4] = {};
	UINT sampleMask = 0;
	ID3D11DepthStencilState* depthState = nullptr;
	UINT stencilRef = 0;
	ID3D11RasterizerState* raster = nullptr;
	D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
	UINT viewportCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
	ID3D11InputLayout* layout = nullptr;
	D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
	Stage<ID3D11VertexShader> vertex;
	Stage<ID3D11PixelShader> pixel;
	Stage<ID3D11GeometryShader> geometry;
	Stage<ID3D11HullShader> hull;
	Stage<ID3D11DomainShader> domain;

	void Take(ID3D11DeviceContext* context) {
		context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, targets, &depth);
		context->OMGetBlendState(&blend, blendFactor, &sampleMask);
		context->OMGetDepthStencilState(&depthState, &stencilRef);
		context->RSGetState(&raster);
		context->RSGetViewports(&viewportCount, viewports);
		context->IAGetInputLayout(&layout);
		context->IAGetPrimitiveTopology(&topology);
		context->VSGetShader(&vertex.shader, vertex.instances, &vertex.count);
		context->PSGetShader(&pixel.shader, pixel.instances, &pixel.count);
		context->GSGetShader(&geometry.shader, geometry.instances, &geometry.count);
		context->HSGetShader(&hull.shader, hull.instances, &hull.count);
		context->DSGetShader(&domain.shader, domain.instances, &domain.count);
	}

	void PutBack(ID3D11DeviceContext* context) {
		context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, targets, depth);
		context->OMSetBlendState(blend, blendFactor, sampleMask);
		context->OMSetDepthStencilState(depthState, stencilRef);
		context->RSSetState(raster);
		context->RSSetViewports(viewportCount, viewports);
		context->IASetInputLayout(layout);
		context->IASetPrimitiveTopology(topology);
		context->VSSetShader(vertex.shader, vertex.instances, vertex.count);
		context->PSSetShader(pixel.shader, pixel.instances, pixel.count);
		context->GSSetShader(geometry.shader, geometry.instances, geometry.count);
		context->HSSetShader(hull.shader, hull.instances, hull.count);
		context->DSSetShader(domain.shader, domain.instances, domain.count);
		for (ID3D11RenderTargetView*& target : targets) {
			Drop(target);
		}
		Drop(depth);
		Drop(blend);
		Drop(depthState);
		Drop(raster);
		Drop(layout);
		vertex.Release();
		pixel.Release();
		geometry.Release();
		hull.Release();
		domain.Release();
	}
};

// One triangle over the whole target, of which the blend state lets only the
// alpha through.
void Draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* view, UInt32 width, UInt32 height) {
	const D3D11_VIEWPORT whole = {0.0f, 0.0f, static_cast<FLOAT>(width), static_cast<FLOAT>(height), 0.0f, 1.0f};
	context->OMSetRenderTargets(1, &view, nullptr);
	context->OMSetBlendState(g_tools.alphaOnly, nullptr, 0xFFFFFFFFu);
	context->OMSetDepthStencilState(nullptr, 0);  // no depth buffer is bound: nothing is tested
	context->RSSetState(nullptr);                 // the default: the triangle faces the viewer, no scissor
	context->RSSetViewports(1, &whole);
	context->IASetInputLayout(nullptr);  // the vertices come from their numbers
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(g_tools.vertex, nullptr, 0);
	context->PSSetShader(g_tools.pixel, nullptr, 0);
	context->GSSetShader(nullptr, nullptr, 0);
	context->HSSetShader(nullptr, nullptr, 0);
	context->DSSetShader(nullptr, nullptr, 0);
	context->Draw(3, 0);
}

}  // namespace

bool MakeOpaque(void* texture, UInt32 writeFormat) {
	ID3D11Texture2D* const target = static_cast<ID3D11Texture2D*>(texture);
	if (target == nullptr || writeFormat == 0) {
		return false;
	}
	D3D11_TEXTURE2D_DESC description = {};
	target->GetDesc(&description);
	ID3D11Device* device = nullptr;
	target->GetDevice(&device);
	if (device == nullptr) {
		return false;
	}
	D3D11_RENDER_TARGET_VIEW_DESC as = {};
	as.Format = static_cast<DXGI_FORMAT>(writeFormat);
	as.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
	ID3D11RenderTargetView* view = nullptr;
	const bool ready = description.SampleDesc.Count == 1 && (description.BindFlags & D3D11_BIND_RENDER_TARGET) != 0 &&
	                   EnsureTools(device) && SUCCEEDED(device->CreateRenderTargetView(target, &as, &view));
	if (ready) {
		ID3D11DeviceContext* context = nullptr;
		device->GetImmediateContext(&context);
		Saved saved;  // some five kilobytes of pointers
		saved.Take(context);
		Draw(context, view, description.Width, description.Height);
		saved.PutBack(context);
		context->Release();
		view->Release();
	}
	device->Release();
	return ready;
}

}  // namespace blvr::render
