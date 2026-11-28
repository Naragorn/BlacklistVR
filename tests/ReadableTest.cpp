// Checks the reckoning behind "can these bytes be read" (core/Readable.h):
// a span of memory against the regions the system reports, one after the
// other.

#include <cstdio>

#include "core/Readable.h"

namespace {

using namespace blvr;
using namespace blvr::mem;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

// Memory as a test sees it: regions in rising order, each readable or not.
struct Region {
	UInt32 base, size;
	bool readable;
};

struct Memory {
	const Region* regions;
	UInt32 count;
};

bool Query(void* context, UInt32 address, RegionInfo& out) {
	const Memory& memory = *static_cast<const Memory*>(context);
	for (UInt32 i = 0; i < memory.count; ++i) {
		const Region& region = memory.regions[i];
		if (address >= region.base && address - region.base < region.size) {
			out = {region.base, region.size, region.readable};
			return true;
		}
	}
	return false;
}

void TestSpans() {
	std::printf("A span against the regions\n");
	const Region regions[] = {
		{0x10000, 0x1000, true},
		{0x11000, 0x2000, true},   // readable, but a region of its own (other attributes)
		{0x13000, 0x1000, false},  // a guard page, say
		{0x14000, 0x1000, true},
	};
	Memory memory = {regions, 4};
	Check(SpanReadable(0x10010, 0x20, &Query, &memory), "inside one region");
	Check(SpanReadable(0x10F00, 0x153C, &Query, &memory), "across two readable regions: readable");
	Check(SpanReadable(0x10000, 0x3000, &Query, &memory), "exactly to the end of the second");
	Check(!SpanReadable(0x10000, 0x3001, &Query, &memory), "one byte into an unreadable region: not readable");
	Check(!SpanReadable(0x12F00, 0x200, &Query, &memory), "starting readable, ending in the unreadable region");
	Check(!SpanReadable(0x13800, 4, &Query, &memory), "inside an unreadable region");
	Check(!SpanReadable(0x14F00, 0x200, &Query, &memory), "running past the last region the system knows");
	Check(!SpanReadable(0x9000, 4, &Query, &memory), "where the system knows no region");
	Check(!SpanReadable(0, 4, &Query, &memory), "a null pointer");
	Check(SpanReadable(0x10010, 0, &Query, &memory), "no bytes asked: nothing to refuse");
}

void TestTop() {
	std::printf("At the top of the address space\n");
	const Region regions[] = {{0xFFFFF000u, 0x1000, true}};
	Memory memory = {regions, 1};
	Check(SpanReadable(0xFFFFF800u, 0x800, &Query, &memory), "up to the last byte");
	Check(!SpanReadable(0xFFFFF800u, 0x801, &Query, &memory), "a span that would wrap around is not readable");
}

}  // namespace

int main() {
	TestSpans();
	TestTop();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
