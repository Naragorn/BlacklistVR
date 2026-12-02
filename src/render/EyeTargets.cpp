#include "render/EyeTargets.h"

#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d11.h>
#include <dxgi.h>

#include "core/Log.h"
#include "render/BlendSwap.h"
#include "render/Bmp.h"

namespace blvr::render {
namespace {

ID3D11Texture2D* g_eyes[2] = {nullptr, nullptr};
D3D11_TEXTURE2D_DESC g_description = {};
bool g_failureSaid = false;
// The screen in the room's picture, its share handle, and the eyes' black.
ID3D11Texture2D* g_screen = nullptr;
D3D11_TEXTURE2D_DESC g_screenDescription = {};
HANDLE g_screenHandle = nullptr;
ID3D11Texture2D* g_black = nullptr;
// The interface's layer: its picture and its share handle.
ID3D11Texture2D* g_layer = nullptr;
D3D11_TEXTURE2D_DESC g_layerDescription = {};
HANDLE g_layerHandle = nullptr;
// The texture the renderer draws the interface into, from KeepWorld to
// CaptureLayer.
ID3D11Texture2D* g_drawnInto = nullptr;

bool SameFrame(const D3D11_TEXTURE2D_DESC& a, const D3D11_TEXTURE2D_DESC& b) {
	return a.Width == b.Width && a.Height == b.Height && a.Format == b.Format;
}

bool EnsureTextures(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& backBuffer) {
	if (g_eyes[0] != nullptr && g_eyes[1] != nullptr && SameFrame(g_description, backBuffer)) {
		return true;
	}
	for (ID3D11Texture2D*& eye : g_eyes) {
		if (eye != nullptr) {
			eye->Release();
			eye = nullptr;
		}
	}
	D3D11_TEXTURE2D_DESC description = {};
	description.Width = backBuffer.Width;
	description.Height = backBuffer.Height;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = backBuffer.Format;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	// The compositor samples it; a render target as well, which is what a
	// runtime that draws into what it is given asks for.
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	for (ID3D11Texture2D*& eye : g_eyes) {
		const HRESULT result = device->CreateTexture2D(&description, nullptr, &eye);
		if (FAILED(result)) {
			if (!g_failureSaid) {
				g_failureSaid = true;
				BLVR_LOG("Eyes: no %ux%u texture of format %u (%08X)", description.Width, description.Height,
				         static_cast<UInt32>(description.Format), static_cast<UInt32>(result));
			}
			return false;
		}
	}
	g_description = description;
	g_failureSaid = false;
	BLVR_LOG("Eyes: two %ux%u textures of format %u (the back buffer has %u sample(s))", description.Width,
	         description.Height, static_cast<UInt32>(description.Format), backBuffer.SampleDesc.Count);
	return true;
}

// A texture another process - the runtime's compositor - can open: this size
// and format, with the legacy share handle the runtime takes
// (vr/OpenVRTypes.h, kTextureTypeDxgiSharedHandle). Made anew when the size
// or the format changes.
bool EnsureShared(ID3D11Device* device, UInt32 width, UInt32 height, DXGI_FORMAT format, const char* what,
                  ID3D11Texture2D*& texture, D3D11_TEXTURE2D_DESC& kept, HANDLE& handle) {
	if (texture != nullptr && kept.Width == width && kept.Height == height && kept.Format == format) {
		return true;
	}
	if (texture != nullptr) {
		texture->Release();
		texture = nullptr;
	}
	handle = nullptr;
	D3D11_TEXTURE2D_DESC description = {};
	description.Width = width;
	description.Height = height;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = format;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	description.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
	HRESULT result = device->CreateTexture2D(&description, nullptr, &texture);
	IDXGIResource* resource = nullptr;
	if (SUCCEEDED(result)) {
		result = texture->QueryInterface(__uuidof(IDXGIResource), reinterpret_cast<void**>(&resource));
	}
	if (SUCCEEDED(result)) {
		result = resource->GetSharedHandle(&handle);
		resource->Release();
	}
	if (FAILED(result) || handle == nullptr) {
		BLVR_LOG("%s: no shareable %ux%u texture of format %u (%08X)", what, description.Width, description.Height,
		         static_cast<UInt32>(description.Format), static_cast<UInt32>(result));
		if (texture != nullptr) {
			texture->Release();
			texture = nullptr;
		}
		handle = nullptr;
		return false;
	}
	kept = description;
	BLVR_LOG("%s: a shareable %ux%u texture of format %u", what, description.Width, description.Height,
	         static_cast<UInt32>(description.Format));
	return true;
}

// The back buffer of a swap chain and its device; false without them. The
// caller releases both.
bool BackBufferOf(void* swapChainPointer, ID3D11Texture2D*& backBuffer, ID3D11Device*& device) {
	backBuffer = nullptr;
	device = nullptr;
	if (swapChainPointer == nullptr) {
		return false;
	}
	auto* swapChain = static_cast<IDXGISwapChain*>(swapChainPointer);
	if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer))) ||
	    backBuffer == nullptr) {
		return false;
	}
	backBuffer->GetDevice(&device);
	if (device == nullptr) {
		backBuffer->Release();
		backBuffer = nullptr;
		return false;
	}
	return true;
}

bool DumpTexture(ID3D11Texture2D* texture, const D3D11_TEXTURE2D_DESC& source, const char* path, UInt32 x, UInt32 y,
                 UInt32 width, UInt32 height, bool alpha = false);

}  // namespace

bool KeepWorld(int eye, void* swapChainPointer) {
	ID3D11Texture2D* backBuffer = nullptr;
	ID3D11Device* device = nullptr;
	if (eye < 0 || eye > 1 || !BackBufferOf(swapChainPointer, backBuffer, device)) {
		return false;
	}
	D3D11_TEXTURE2D_DESC description;
	backBuffer->GetDesc(&description);
	ID3D11DeviceContext* context = nullptr;
	device->GetImmediateContext(&context);
	ID3D11RenderTargetView* bound = nullptr;
	context->OMGetRenderTargets(1, &bound, nullptr);
	ID3D11Resource* target = nullptr;
	if (bound != nullptr) {
		bound->GetResource(&target);
	}
	// What the renderer draws the interface into: the swap chain's frame, or
	// - as measured (run win-hud-room-hub of 19:03) - a texture of its own of
	// the frame's size and format, which it copies to the frame afterwards.
	ID3D11Texture2D* drawn = nullptr;
	D3D11_TEXTURE2D_DESC into = {};
	if (target != nullptr && SUCCEEDED(target->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&drawn)))) {
		drawn->GetDesc(&into);
	}
	// 0: ours to take; 1: no texture bound; 2: another size or format than
	// the frame's, or multisampled - no eye's picture.
	const int state = drawn == nullptr ? 1 : (!SameFrame(into, description) || into.SampleDesc.Count != 1 ||
	                                          description.SampleDesc.Count != 1) ? 2 : 0;
	static int s_said = -1;
	static bool s_own = false;
	const bool own = drawn != nullptr && drawn != backBuffer;
	if (state != s_said || own != s_own) {
		s_said = state;
		s_own = own;
		if (state == 1) {
			BLVR_LOG("Layer: where the interface begins the renderer has %s bound - not taken",
			         bound == nullptr ? "no render target" : "a target that is no texture");
		} else {
			BLVR_LOG("Layer: where the interface begins the renderer draws into %s - %ux%u of format %u, %u sample(s), bound "
			         "as %X; the swap chain's frame is %ux%u of format %u, %u sample(s) - %s",
			         own ? "a texture of its own" : "the swap chain's frame", into.Width, into.Height,
			         static_cast<UInt32>(into.Format), into.SampleDesc.Count, into.BindFlags, description.Width,
			         description.Height, static_cast<UInt32>(description.Format), description.SampleDesc.Count,
			         state == 0 ? "taken" : "not taken");
		}
	}
	bool kept = false;
	if (state == 0 && EnsureTextures(device, description)) {
		context->CopyResource(g_eyes[eye], drawn);
		const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
		context->ClearRenderTargetView(bound, clear);
		// Kept until the render presents: the interface's picture is read
		// from where it was drawn (CaptureLayer).
		if (g_drawnInto != nullptr) {
			g_drawnInto->Release();
		}
		g_drawnInto = drawn;
		drawn = nullptr;
		BeginLayerBlend(context);
		kept = true;
	}
	if (drawn != nullptr) {
		drawn->Release();
	}
	if (target != nullptr) {
		target->Release();
	}
	if (bound != nullptr) {
		bound->Release();
	}
	context->Release();
	device->Release();
	backBuffer->Release();
	return kept;
}

void* CaptureLayer(void* swapChainPointer, UInt32 x, UInt32 y, UInt32 width, UInt32 height) {
	ID3D11Texture2D* backBuffer = nullptr;
	ID3D11Device* device = nullptr;
	if (!BackBufferOf(swapChainPointer, backBuffer, device)) {
		return nullptr;
	}
	void* handle = nullptr;
	ID3D11Texture2D* drawn = g_drawnInto;
	g_drawnInto = nullptr;
	D3D11_TEXTURE2D_DESC description = {};
	if (drawn != nullptr) {
		drawn->GetDesc(&description);
	}
	const bool inside = drawn != nullptr && width != 0 && height != 0 && x < description.Width && y < description.Height &&
	                    width <= description.Width - x && height <= description.Height - y;
	if (inside && EnsureShared(device, width, height, description.Format, "Layer", g_layer, g_layerDescription, g_layerHandle)) {
		ID3D11DeviceContext* context = nullptr;
		device->GetImmediateContext(&context);
		const D3D11_BOX box = {x, y, 0, x + width, y + height, 1};
		context->CopySubresourceRegion(g_layer, 0, 0, 0, 0, drawn, 0, &box);
		context->Flush();
		context->Release();
		handle = g_layerHandle;
	}
	if (drawn != nullptr) {
		drawn->Release();
	}
	device->Release();
	backBuffer->Release();
	return handle;
}

namespace {

// A clear texture at least this large, for emptying a rectangle of the
// layer's picture by a copy.
ID3D11Texture2D* g_clear = nullptr;
D3D11_TEXTURE2D_DESC g_clearDescription = {};

bool EnsureClear(ID3D11Device* device, ID3D11DeviceContext* context, UInt32 width, UInt32 height, DXGI_FORMAT format) {
	if (g_clear != nullptr && g_clearDescription.Width >= width && g_clearDescription.Height >= height &&
	    g_clearDescription.Format == format) {
		return true;
	}
	if (g_clear != nullptr) {
		g_clear->Release();
		g_clear = nullptr;
	}
	D3D11_TEXTURE2D_DESC description = {};
	description.Width = width;
	description.Height = height;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = format;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_RENDER_TARGET;
	ID3D11RenderTargetView* view = nullptr;
	if (FAILED(device->CreateTexture2D(&description, nullptr, &g_clear)) ||
	    FAILED(device->CreateRenderTargetView(g_clear, nullptr, &view))) {
		if (g_clear != nullptr) {
			g_clear->Release();
			g_clear = nullptr;
		}
		return false;
	}
	const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	context->ClearRenderTargetView(view, clear);
	view->Release();
	g_clearDescription = description;
	return true;
}

}  // namespace

void* CaptureLayerPair(void* swapChainPointer, UInt32 x, UInt32 y, UInt32 width, UInt32 height, const LayerMove* moves,
                       UInt32 moveCount) {
	ID3D11Texture2D* backBuffer = nullptr;
	ID3D11Device* device = nullptr;
	if (!BackBufferOf(swapChainPointer, backBuffer, device)) {
		return nullptr;
	}
	void* handle = nullptr;
	ID3D11Texture2D* drawn = g_drawnInto;
	g_drawnInto = nullptr;
	D3D11_TEXTURE2D_DESC description = {};
	if (drawn != nullptr) {
		drawn->GetDesc(&description);
	}
	const bool inside = drawn != nullptr && width != 0 && height != 0 && x < description.Width && y < description.Height &&
	                    width <= description.Width - x && height <= description.Height - y;
	ID3D11DeviceContext* context = nullptr;
	device->GetImmediateContext(&context);
	if (inside && EnsureShared(device, 2 * width, height, description.Format, "Layer", g_layer, g_layerDescription, g_layerHandle) &&
	    (moveCount == 0 || EnsureClear(device, context, width, height, description.Format))) {
		for (int eye = 0; eye < 2; ++eye) {
			const UInt32 half = static_cast<UInt32>(eye) * width;
			const D3D11_BOX all = {x, y, 0, x + width, y + height, 1};
			context->CopySubresourceRegion(g_layer, 0, half, 0, 0, drawn, 0, &all);
			// Every rectangle emptied first, then every one put at its place for
			// this eye: a moved one may lie over where another was.
			for (UInt32 i = 0; i < moveCount; ++i) {
				const LayerMove& move = moves[i];
				const D3D11_BOX empty = {0, 0, 0, static_cast<UINT>(move.width), static_cast<UINT>(move.height), 1};
				context->CopySubresourceRegion(g_layer, 0, half + static_cast<UINT>(move.x), static_cast<UINT>(move.y), 0, g_clear, 0,
				                               &empty);
			}
			for (UInt32 i = 0; i < moveCount; ++i) {
				SInt32 sx, sy, w, h, tx, ty;
				if (!MoveFor(moves[i], eye, width, height, sx, sy, w, h, tx, ty)) {
					continue;
				}
				const D3D11_BOX from = {x + static_cast<UINT>(sx), y + static_cast<UINT>(sy), 0, x + static_cast<UINT>(sx + w),
				                        y + static_cast<UINT>(sy + h), 1};
				context->CopySubresourceRegion(g_layer, 0, half + static_cast<UINT>(tx), static_cast<UINT>(ty), 0, drawn, 0, &from);
			}
		}
		context->Flush();
		handle = g_layerHandle;
	}
	context->Release();
	if (drawn != nullptr) {
		drawn->Release();
	}
	device->Release();
	backBuffer->Release();
	return handle;
}

void RestoreFrame(int eye, void* swapChainPointer) {
	ID3D11Texture2D* backBuffer = nullptr;
	ID3D11Device* device = nullptr;
	if (eye < 0 || eye > 1 || g_eyes[eye] == nullptr || !BackBufferOf(swapChainPointer, backBuffer, device)) {
		return;
	}
	D3D11_TEXTURE2D_DESC description;
	backBuffer->GetDesc(&description);
	if (SameFrame(g_description, description) && description.SampleDesc.Count == 1) {
		ID3D11DeviceContext* context = nullptr;
		device->GetImmediateContext(&context);
		context->CopyResource(backBuffer, g_eyes[eye]);
		context->Release();
	}
	device->Release();
	backBuffer->Release();
}

bool LayerTextureSize(UInt32& width, UInt32& height) {
	if (g_layer == nullptr) {
		return false;
	}
	width = g_layerDescription.Width;
	height = g_layerDescription.Height;
	return true;
}

bool DumpLayer(const char* path, bool alpha) {
	return g_layer != nullptr && DumpTexture(g_layer, g_layerDescription, path, 0, 0, g_layerDescription.Width,
	                                         g_layerDescription.Height, alpha);
}

void* CaptureScreen(void* swapChainPointer) {
	ID3D11Texture2D* backBuffer = nullptr;
	ID3D11Device* device = nullptr;
	if (!BackBufferOf(swapChainPointer, backBuffer, device)) {
		return nullptr;
	}
	D3D11_TEXTURE2D_DESC description;
	backBuffer->GetDesc(&description);
	void* handle = nullptr;
	if (EnsureShared(device, description.Width, description.Height, description.Format, "Screen", g_screen,
	                 g_screenDescription, g_screenHandle)) {
		ID3D11DeviceContext* context = nullptr;
		device->GetImmediateContext(&context);
		if (context != nullptr) {
			if (description.SampleDesc.Count > 1) {
				context->ResolveSubresource(g_screen, 0, backBuffer, 0, description.Format);
			} else {
				context->CopyResource(g_screen, backBuffer);
			}
			context->Flush();
			context->Release();
			handle = g_screenHandle;
		}
	}
	device->Release();
	backBuffer->Release();
	return handle;
}

void* ScreenTexture() { return g_screen; }

void* LayerTexture() { return g_layer; }

bool ScreenTextureSize(UInt32& width, UInt32& height) {
	if (g_screen == nullptr) {
		return false;
	}
	width = g_screenDescription.Width;
	height = g_screenDescription.Height;
	return true;
}

void* BlackTexture(void* swapChainPointer) {
	if (g_black != nullptr) {
		return g_black;
	}
	ID3D11Texture2D* backBuffer = nullptr;
	ID3D11Device* device = nullptr;
	if (!BackBufferOf(swapChainPointer, backBuffer, device)) {
		return nullptr;
	}
	static const UInt32 pixels[16 * 16] = {};
	D3D11_TEXTURE2D_DESC description = {};
	description.Width = 16;
	description.Height = 16;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	D3D11_SUBRESOURCE_DATA data = {};
	data.pSysMem = pixels;
	data.SysMemPitch = 16 * 4;
	if (FAILED(device->CreateTexture2D(&description, &data, &g_black))) {
		g_black = nullptr;
	}
	device->Release();
	backBuffer->Release();
	return g_black;
}

bool DumpScreen(const char* path, UInt32 x, UInt32 y, UInt32 width, UInt32 height) {
	return g_screen != nullptr && DumpTexture(g_screen, g_screenDescription, path, x, y, width, height);
}

bool CaptureEye(int eye, void* swapChainPointer) {
	if (eye < 0 || eye > 1 || swapChainPointer == nullptr) {
		return false;
	}
	auto* swapChain = static_cast<IDXGISwapChain*>(swapChainPointer);
	ID3D11Texture2D* backBuffer = nullptr;
	if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer))) ||
	    backBuffer == nullptr) {
		return false;
	}
	ID3D11Device* device = nullptr;
	backBuffer->GetDevice(&device);
	D3D11_TEXTURE2D_DESC description;
	backBuffer->GetDesc(&description);
	bool captured = false;
	if (device != nullptr && EnsureTextures(device, description)) {
		ID3D11DeviceContext* context = nullptr;
		device->GetImmediateContext(&context);
		if (context != nullptr) {
			if (description.SampleDesc.Count > 1) {
				context->ResolveSubresource(g_eyes[eye], 0, backBuffer, 0, description.Format);
			} else {
				context->CopyResource(g_eyes[eye], backBuffer);
			}
			context->Release();
			captured = true;
		}
	}
	if (device != nullptr) {
		device->Release();
	}
	backBuffer->Release();
	return captured;
}

void* EyeTexture(int eye) { return eye >= 0 && eye <= 1 ? g_eyes[eye] : nullptr; }

bool EyeTextureSize(UInt32& width, UInt32& height) {
	if (g_eyes[0] == nullptr) {
		return false;
	}
	width = g_description.Width;
	height = g_description.Height;
	return true;
}

bool DumpEye(int eye, const char* path, UInt32 x, UInt32 y, UInt32 width, UInt32 height) {
	return eye >= 0 && eye <= 1 && g_eyes[eye] != nullptr &&
	       DumpTexture(g_eyes[eye], g_description, path, x, y, width, height);
}

namespace {

bool DumpTexture(ID3D11Texture2D* texture, const D3D11_TEXTURE2D_DESC& source, const char* path, UInt32 x, UInt32 y,
                 UInt32 width, UInt32 height, bool alpha) {
	if (x >= source.Width || y >= source.Height) {
		return false;
	}
	width = width < source.Width - x ? width : source.Width - x;
	height = height < source.Height - y ? height : source.Height - y;
	if (width == 0 || height == 0) {
		return false;
	}
	const bool bgra = source.Format == DXGI_FORMAT_B8G8R8A8_UNORM || source.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
	const bool rgba = source.Format == DXGI_FORMAT_R8G8B8A8_UNORM || source.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	if (!bgra && !rgba) {
		BLVR_LOG("Eyes: no dump of format %u (only 8-bit RGBA and BGRA)", static_cast<UInt32>(source.Format));
		return false;
	}
	ID3D11Device* device = nullptr;
	texture->GetDevice(&device);
	ID3D11DeviceContext* context = nullptr;
	device->GetImmediateContext(&context);

	D3D11_TEXTURE2D_DESC description = source;
	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.MiscFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D* staging = nullptr;
	bool written = false;
	if (SUCCEEDED(device->CreateTexture2D(&description, nullptr, &staging))) {
		context->CopyResource(staging, texture);
		D3D11_MAPPED_SUBRESOURCE mapped = {};
		if (SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
			const HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file != INVALID_HANDLE_VALUE) {
				UInt8 header[kBmpHeaderSize];
				FillBmpHeader(header, width, height);
				DWORD done = 0;
				written = WriteFile(file, header, sizeof(header), &done, nullptr) != 0;
				std::vector<UInt8> row(BmpRowSize(width));
				for (UInt32 line = 0; line < height && written; ++line) {
					const UInt8* pixels = static_cast<const UInt8*>(mapped.pData) + static_cast<size_t>(y + line) * mapped.RowPitch +
					                      static_cast<size_t>(x) * 4;
					if (alpha) {
						FillBmpAlphaRow(pixels, width, row.data());
					} else {
						FillBmpRow(pixels, width, bgra, row.data());
					}
					written = WriteFile(file, row.data(), static_cast<DWORD>(row.size()), &done, nullptr) != 0;
				}
				CloseHandle(file);
			}
			context->Unmap(staging, 0);
		}
		staging->Release();
	}
	context->Release();
	device->Release();
	return written;
}

}  // namespace

}  // namespace blvr::render
