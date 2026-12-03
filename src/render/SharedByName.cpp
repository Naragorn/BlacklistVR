#include "render/SharedByName.h"

#include <cwchar>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <winternl.h>

#include <d3d11_1.h>

#include "core/Log.h"

namespace blvr::render {

namespace {

// ID3D11Device1's table (READ: d3d11_1.h): IUnknown's three, ID3D11Device's
// forty (3 to 42), then GetImmediateContext1 43, CreateDeferredContext1 44,
// CreateBlendState1 45, CreateRasterizerState1 46, CreateDeviceContextState
// 47, OpenSharedResource1 48, OpenSharedResourceByName 49. MEASURED: the
// probe below gets "not implemented" through this entry on DXVK, the answer
// its OpenSharedResourceByName gives (run chasm-linux-shared).
constexpr UInt32 kOpenByNameSlot = 49;

using OpenByNameFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device1*, LPCWSTR, DWORD, REFIID, void**);

// D3DKMT_OPENNTHANDLEFROMNAME (READ: d3dkmthk.h) and gdi32's function for it.
struct OpenNtHandleFromName {
	DWORD desiredAccess;
	OBJECT_ATTRIBUTES* attributes;
	HANDLE handle;
};
using OpenNtHandleFromNameFn = LONG(WINAPI*)(OpenNtHandleFromName*);

OpenByNameFn g_own = nullptr;
OpenNtHandleFromNameFn g_openNtHandle = nullptr;

HRESULT STDMETHODCALLTYPE OpenByNameHook(ID3D11Device1* device, LPCWSTR name, DWORD access, REFIID type, void** out) {
	const HRESULT own = g_own(device, name, access, type, out);
	if (!AsksKernel(own)) {
		return own;
	}
	DWORD session = 0;
	ProcessIdToSessionId(GetCurrentProcessId(), &session);
	wchar_t path[512];
	if (!ObjectPath(session, name, path, 512)) {
		return own;
	}
	UNICODE_STRING text;
	text.Length = static_cast<USHORT>(std::wcslen(path) * sizeof(wchar_t));
	text.MaximumLength = static_cast<USHORT>(text.Length + sizeof(wchar_t));
	text.Buffer = path;
	OBJECT_ATTRIBUTES attributes = {};
	attributes.Length = sizeof(attributes);
	attributes.ObjectName = &text;
	attributes.Attributes = OBJ_CASE_INSENSITIVE;
	OpenNtHandleFromName ask = {access, &attributes, nullptr};
	const LONG status = g_openNtHandle(&ask);
	// Said for the first of each: a texture that is not there yet is asked
	// for again and again.
	static LONG s_status = 0;
	if (status != 0 || ask.handle == nullptr) {
		if (status != s_status) {
			s_status = status;
			BLVR_LOG("Shared: the kernel has no handle for '%ls' (status %08lX) - the device's own answer stands", name,
			         static_cast<unsigned long>(status));
		}
		return own;
	}
	const HRESULT opened = device->OpenSharedResource1(ask.handle, type, out);
	CloseHandle(ask.handle);
	static HRESULT s_opened = 1;
	if (opened != s_opened) {
		s_opened = opened;
		BLVR_LOG("Shared: '%ls' opened by the kernel's handle for its name - the device answers %08lX", name,
		         static_cast<unsigned long>(opened));
	}
	return opened;
}

}  // namespace

bool OpenByNameThroughKernel(void* devicePointer) {
	static bool s_done = false, s_result = false;
	if (s_done || devicePointer == nullptr) {
		return s_result;
	}
	s_done = true;
	ID3D11Device1* device = nullptr;
	if (FAILED(static_cast<ID3D11Device*>(devicePointer)->QueryInterface(__uuidof(ID3D11Device1), reinterpret_cast<void**>(&device))) ||
	    device == nullptr) {
		BLVR_LOG("Shared: the game's device has no ID3D11Device1 - shared textures are opened as the device can");
		return false;
	}
	void** table = *reinterpret_cast<void***>(device);
	// A name nothing has: a device that opens by name says so, DXVK says
	// "not implemented".
	void* nothing = nullptr;
	const HRESULT probe = reinterpret_cast<OpenByNameFn>(table[kOpenByNameSlot])(
	    device, L"Local\\BlacklistVR_no_such_texture", 0x80000001, __uuidof(ID3D11Texture2D), &nothing);
	HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
	g_openNtHandle = gdi != nullptr ? reinterpret_cast<OpenNtHandleFromNameFn>(GetProcAddress(gdi, "D3DKMTOpenNtHandleFromName")) : nullptr;
	if (!AsksKernel(probe)) {
		BLVR_LOG("Shared: the device opens shared textures by name itself (a name nothing has: %08lX)",
		         static_cast<unsigned long>(probe));
	} else if (g_openNtHandle == nullptr) {
		BLVR_LOG("Shared: the device cannot open a shared texture by name, and gdi32 has no D3DKMTOpenNtHandleFromName");
	} else {
		DWORD before = 0;
		if (VirtualProtect(&table[kOpenByNameSlot], sizeof(void*), PAGE_READWRITE, &before)) {
			g_own = reinterpret_cast<OpenByNameFn>(table[kOpenByNameSlot]);
			table[kOpenByNameSlot] = reinterpret_cast<void*>(&OpenByNameHook);
			VirtualProtect(&table[kOpenByNameSlot], sizeof(void*), before, &before);
			s_result = true;
			BLVR_LOG("Shared: the device cannot open a shared texture by name (not implemented) - the kernel is asked for "
			         "the name's handle and the device opens that");
		} else {
			BLVR_LOG("Shared: the device's table cannot be written (error %lu) - shared textures by name stay unopened",
			         GetLastError());
		}
	}
	device->Release();
	return s_result;
}

}  // namespace blvr::render
