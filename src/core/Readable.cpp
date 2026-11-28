#include "core/Readable.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace blvr::mem {
namespace {

bool QueryWindows(void*, UInt32 address, RegionInfo& out) {
	MEMORY_BASIC_INFORMATION info;
	if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) == 0) {
		return false;
	}
	out.base = reinterpret_cast<UInt32>(info.BaseAddress);
	out.size = static_cast<UInt32>(info.RegionSize);
	out.readable = info.State == MEM_COMMIT && (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0;
	return true;
}

}  // namespace

bool Readable(const void* address, UInt32 size) {
	return SpanReadable(reinterpret_cast<UInt32>(address), size, &QueryWindows, nullptr);
}

}  // namespace blvr::mem
