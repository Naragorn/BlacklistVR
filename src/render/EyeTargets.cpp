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

}  // namespace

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
	if (eye < 0 || eye > 1 || g_eyes[eye] == nullptr || x >= g_description.Width || y >= g_description.Height) {
		return false;
	}
	width = width < g_description.Width - x ? width : g_description.Width - x;
	height = height < g_description.Height - y ? height : g_description.Height - y;
	if (width == 0 || height == 0) {
		return false;
	}
	const bool bgra = g_description.Format == DXGI_FORMAT_B8G8R8A8_UNORM ||
	                  g_description.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
	const bool rgba = g_description.Format == DXGI_FORMAT_R8G8B8A8_UNORM ||
	                  g_description.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	if (!bgra && !rgba) {
		BLVR_LOG("Eyes: no dump of format %u (only 8-bit RGBA and BGRA)", static_cast<UInt32>(g_description.Format));
		return false;
	}
	ID3D11Device* device = nullptr;
	g_eyes[eye]->GetDevice(&device);
	ID3D11DeviceContext* context = nullptr;
	device->GetImmediateContext(&context);

	D3D11_TEXTURE2D_DESC description = g_description;
	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D* staging = nullptr;
	bool written = false;
	if (SUCCEEDED(device->CreateTexture2D(&description, nullptr, &staging))) {
		context->CopyResource(staging, g_eyes[eye]);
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

}  // namespace blvr::render
