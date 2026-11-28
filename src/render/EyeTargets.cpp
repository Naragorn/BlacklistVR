#include "render/EyeTargets.h"

#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d11.h>
#include <dxgi.h>

#include "core/Log.h"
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

// The screen's texture: the back buffer's size and format, shareable.
bool EnsureScreen(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& backBuffer) {
	if (g_screen != nullptr && SameFrame(g_screenDescription, backBuffer)) {
		return true;
	}
	if (g_screen != nullptr) {
		g_screen->Release();
		g_screen = nullptr;
	}
	g_screenHandle = nullptr;
	D3D11_TEXTURE2D_DESC description = {};
	description.Width = backBuffer.Width;
	description.Height = backBuffer.Height;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = backBuffer.Format;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	// The legacy share handle: the kind the runtime opens (vr/OpenVRTypes.h,
	// kTextureTypeDxgiSharedHandle).
	description.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
	HRESULT result = device->CreateTexture2D(&description, nullptr, &g_screen);
	IDXGIResource* resource = nullptr;
	if (SUCCEEDED(result)) {
		result = g_screen->QueryInterface(__uuidof(IDXGIResource), reinterpret_cast<void**>(&resource));
	}
	if (SUCCEEDED(result)) {
		result = resource->GetSharedHandle(&g_screenHandle);
		resource->Release();
	}
	if (FAILED(result) || g_screenHandle == nullptr) {
		BLVR_LOG("Screen: no shareable %ux%u texture of format %u (%08X)", description.Width, description.Height,
		         static_cast<UInt32>(description.Format), static_cast<UInt32>(result));
		if (g_screen != nullptr) {
			g_screen->Release();
			g_screen = nullptr;
		}
		g_screenHandle = nullptr;
		return false;
	}
	g_screenDescription = description;
	BLVR_LOG("Screen: a shareable %ux%u texture of format %u", description.Width, description.Height,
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
                 UInt32 width, UInt32 height);

}  // namespace

void* CaptureScreen(void* swapChainPointer) {
	ID3D11Texture2D* backBuffer = nullptr;
	ID3D11Device* device = nullptr;
	if (!BackBufferOf(swapChainPointer, backBuffer, device)) {
		return nullptr;
	}
	D3D11_TEXTURE2D_DESC description;
	backBuffer->GetDesc(&description);
	void* handle = nullptr;
	if (EnsureScreen(device, description)) {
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
                 UInt32 width, UInt32 height) {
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
					FillBmpRow(static_cast<const UInt8*>(mapped.pData) + static_cast<size_t>(y + line) * mapped.RowPitch +
					               static_cast<size_t>(x) * 4,
					           width, bgra, row.data());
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
