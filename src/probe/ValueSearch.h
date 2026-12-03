#pragma once

#include "core/Types.h"

namespace blvr::probe {

// The access watch's places found (probe/AccessWatch.h, "found+0"): where in
// the game's memory a run of 32-bit numbers stands - a count the game shows,
// such as the rounds in the gun and in reserve, "12,23", whose owner is not
// known yet. The watch then tells who writes it.
//
// This is the reckoning over a piece of memory already read; the walk over the
// process's memory is probe/AccessWatch.cpp's.
//
// Pure; tests/ValueSearchTest.cpp.

constexpr UInt32 kSearchValues = 8;    // numbers in a run at most
// Places kept at most. MEASURED (run chasm-linux-ammo-watch of 16:17): the
// pistol's 12 and 23 stood in 30 places of 967 MB.
constexpr UInt32 kSearchMatches = 64;

struct SearchResult {
	UInt32 address[kSearchMatches] = {};
	UInt32 kept = 0;   // places in `address`
	UInt32 total = 0;  // places found, kept or not
};

// "12,23" or "12, -1, 23" as numbers: decimal, separated by commas. Anything
// else - a letter, an empty place, more than 32 bits, a ninth number - asks
// for nothing: 0, and no number is wrong.
inline UInt32 ParseValues(const char* text, SInt32* values) {
	if (text == nullptr) {
		return 0;
	}
	UInt32 count = 0;
	const char* at = text;
	for (;;) {
		while (*at == ' ' || *at == '\t') {
			++at;
		}
		const bool negative = *at == '-';
		if (negative) {
			++at;
		}
		// The size of the number, a 64-bit sum: nothing over 32 bits gets by.
		UInt64 magnitude = 0;
		UInt32 digits = 0;
		for (; *at >= '0' && *at <= '9'; ++at, ++digits) {
			magnitude = magnitude * 10 + static_cast<UInt64>(*at - '0');
			if (magnitude > 2147483648ULL) {
				return 0;
			}
		}
		if (digits == 0 || count == kSearchValues || (!negative && magnitude == 2147483648ULL)) {
			return 0;
		}
		// Two's complement: the negative of 2147483648 is the smallest number.
		const UInt32 bits = static_cast<UInt32>(magnitude);
		values[count++] = static_cast<SInt32>(negative ? 0u - bits : bits);
		while (*at == ' ' || *at == '\t') {
			++at;
		}
		if (*at == '\0') {
			return count;
		}
		if (*at != ',') {
			return 0;
		}
		++at;
	}
}

// Whether the 4 * `count` bytes at `bytes` hold the run of `count` numbers
// (little-endian, as the game keeps them). No numbers: no run.
inline bool HoldsRun(const UInt8* bytes, const SInt32* values, UInt32 count) {
	if (bytes == nullptr || count == 0) {
		return false;
	}
	for (UInt32 i = 0; i < count; ++i) {
		const UInt8* word = bytes + 4 * i;
		const UInt32 value = static_cast<UInt32>(word[0]) | (static_cast<UInt32>(word[1]) << 8) |
		                     (static_cast<UInt32>(word[2]) << 16) | (static_cast<UInt32>(word[3]) << 24);
		if (value != static_cast<UInt32>(values[i])) {
			return false;
		}
	}
	return true;
}

// Every place in `data` - `size` bytes that stand at address `base` - where the
// run of `count` numbers starts on the four-byte grid, added to `result` in
// order. A run that would go on past the end is not there: whoever reads
// memory in pieces gives each piece the first count-1 numbers of the next one
// as well.
inline void FindRun(const UInt8* data, UInt32 size, UInt32 base, const SInt32* values, UInt32 count, SearchResult& result) {
	if (data == nullptr || count == 0 || count > kSearchValues || size < 4 * count) {
		return;
	}
	const UInt32 last = size - 4 * count;
	for (UInt32 offset = 0; offset <= last; offset += 4) {
		if (!HoldsRun(data + offset, values, count)) {
			continue;
		}
		if (result.kept < kSearchMatches) {
			result.address[result.kept++] = base + offset;
		}
		++result.total;
	}
}

// The search made again on the places found: those for which `holds(address)`
// says they hold the run asked for now stay, in order, and are all that is
// found. The count goes down by the game's own doing - shots - and what goes
// down with it is the count; what does not is a copy left behind.
template <typename Holds>
inline void KeepPlaces(SearchResult& result, Holds holds) {
	UInt32 kept = 0;
	for (UInt32 i = 0; i < result.kept; ++i) {
		if (holds(result.address[i])) {
			result.address[kept++] = result.address[i];
		}
	}
	result.kept = kept;
	result.total = kept;
}

}  // namespace blvr::probe
