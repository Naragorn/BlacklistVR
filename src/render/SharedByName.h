#pragma once

#include "core/Types.h"

namespace blvr::render {

// A shared texture opened by its name where the Direct3D 11 device cannot.
//
// The Chasms VR Framework shares its textures by name (its crates/gpu,
// texture.rs: CreateSharedHandle with a name, OpenSharedResourceByName), and
// its adapter opens them on the game's device and on a device of its own.
// Under Proton both are DXVK's, whose OpenSharedResourceByName answers "not
// implemented" (MEASURED 2026-12-03, run chasm-linux, GE-Proton11-5 with DXVK
// 3.0.2: "by name on a helper device: Not implemented. (0x80004001)"; READ:
// the same text in DXVK 3.1.1's d3d11.dll). The texture is there under its
// name all the same: DXVK's CreateSharedHandle gives the name to the kernel
// (READ: DXVK's d3d11_resource.cpp, D3DKMTShareObjects with
// \Sessions\<n>\BaseNamedObjects\<name>). So the kernel is asked for a handle
// by that name (D3DKMTOpenNtHandleFromName, which Windows has too) and the
// device opens the handle (OpenSharedResource1). MEASURED the same day (run
// chasm-linux-nosa): "opened by the kernel's handle for its name - the device
// answers 00000000", and the runtime takes the eyes' pictures - once the
// texture has a name at all (docs/status.md, "Under Proton").
//
// Only where the device says "not implemented": a device that can open by
// name - every one on Windows - is not touched in what it does.
//
// The decisions are here, pure; tests/SharedByNameTest.cpp. The hook is
// render/SharedByName.cpp.

// Whether the kernel is asked after the device's own answer (an HRESULT):
// only after E_NOTIMPL. Any other failure is the device's answer.
inline bool AsksKernel(long result) { return static_cast<unsigned long>(result) == 0x80004001ul; }

// The path of a named object of a session in the kernel's namespace, as DXVK
// names a shared texture's handle. False - and an empty text - without a
// name, without room, or when it does not fit with its end.
template <typename Char>
bool ObjectPath(UInt32 session, const Char* name, Char* out, UInt32 capacity) {
	if (out == nullptr || capacity == 0) {
		return false;
	}
	out[0] = 0;
	if (name == nullptr || name[0] == 0) {
		return false;
	}
	UInt32 length = 0;
	const auto put = [&](Char c) {
		if (length + 1 < capacity) {
			out[length] = c;
		}
		++length;
	};
	for (const char* c = "\\Sessions\\"; *c != 0; ++c) {
		put(static_cast<Char>(*c));
	}
	char digits[10];
	UInt32 count = 0;
	do {
		digits[count++] = static_cast<char>('0' + session % 10);
		session /= 10;
	} while (session != 0);
	while (count != 0) {
		put(static_cast<Char>(digits[--count]));
	}
	for (const char* c = "\\BaseNamedObjects\\"; *c != 0; ++c) {
		put(static_cast<Char>(*c));
	}
	for (; *name != 0; ++name) {
		put(*name);
	}
	if (length + 1 > capacity) {
		out[0] = 0;
		return false;
	}
	out[length] = 0;
	return true;
}

// Makes every Direct3D 11 device of the kind of `device` (an ID3D11Device*)
// open a shared texture by name through the kernel where it cannot itself.
// Once; false when the device has no ID3D11Device1 or its table cannot be
// written. Says what it did in the log.
bool OpenByNameThroughKernel(void* device);

}  // namespace blvr::render
