#pragma once

#include "core/Types.h"

namespace blvr::mem {

// Whether `size` bytes at an address can be read without a fault: the plugin
// looks into the game's objects through pointers it found, and a pointer may
// be stale.
//
// The system reports memory in regions - runs of pages with the same
// attributes. An object may lie across two of them, both readable: a check
// that stops at the first region's end refuses it. So the span is walked
// region by region.
//
// SpanReadable is the reckoning, over any source of regions
// (tests/ReadableTest.cpp); Readable asks Windows (core/Readable.cpp).

struct RegionInfo {
	UInt32 base = 0;
	UInt32 size = 0;
	bool readable = false;  // committed, and neither without access nor guarded
};

// Fills `out` with the region an address lies in; false where the system
// knows none.
using RegionQuery = bool (*)(void* context, UInt32 address, RegionInfo& out);

inline bool SpanReadable(UInt32 address, UInt32 size, RegionQuery query, void* context) {
	if (size == 0) {
		return true;
	}
	// Null, or a span that would run past the top of the address space.
	if (address == 0 || address + (size - 1) < address) {
		return false;
	}
	UInt32 at = address;
	UInt32 left = size;
	while (left != 0) {
		RegionInfo region;
		if (!query(context, at, region) || !region.readable || region.size == 0 || at < region.base) {
			return false;
		}
		const UInt32 inRegion = region.size - (at - region.base);
		if (inRegion >= left) {
			return true;
		}
		at += inRegion;
		left -= inRegion;
	}
	return true;
}

bool Readable(const void* address, UInt32 size);

}  // namespace blvr::mem
