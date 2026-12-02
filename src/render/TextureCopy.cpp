#include "render/TextureCopy.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d11.h>

namespace blvr::render {

bool FactsOf(void* texture, TextureFacts& out) {
	if (texture == nullptr) {
		return false;
	}
	D3D11_TEXTURE2D_DESC description = {};
	static_cast<ID3D11Texture2D*>(texture)->GetDesc(&description);
	out.width = description.Width;
	out.height = description.Height;
	out.format = static_cast<UInt32>(description.Format);
	out.samples = description.SampleDesc.Count;
	return true;
}

void Hold(void* texture) {
	if (texture != nullptr) {
		static_cast<ID3D11Texture2D*>(texture)->AddRef();
	}
}

void LetGo(void* texture) {
	if (texture != nullptr) {
		static_cast<ID3D11Texture2D*>(texture)->Release();
	}
}

void* DeviceOf(void* texture) {
	if (texture == nullptr) {
		return nullptr;
	}
	ID3D11Device* device = nullptr;
	static_cast<ID3D11Texture2D*>(texture)->GetDevice(&device);
	if (device != nullptr) {
		device->Release();  // the texture holds it
	}
	return device;
}

bool CopyPart(void* from, UInt32 x, UInt32 y, UInt32 width, UInt32 height, void* to) {
	if (from == nullptr || to == nullptr) {
		return false;
	}
	ID3D11Device* device = nullptr;
	static_cast<ID3D11Texture2D*>(from)->GetDevice(&device);
	if (device == nullptr) {
		return false;
	}
	ID3D11DeviceContext* context = nullptr;
	device->GetImmediateContext(&context);
	const D3D11_BOX box = {x, y, 0, x + width, y + height, 1};
	context->CopySubresourceRegion(static_cast<ID3D11Texture2D*>(to), 0, 0, 0, 0, static_cast<ID3D11Texture2D*>(from), 0, &box);
	context->Release();
	device->Release();
	return true;
}

}  // namespace blvr::render
