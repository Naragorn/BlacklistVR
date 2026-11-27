#pragma once

#include "core/Types.h"

namespace blvr::pattern {

// A byte pattern with wildcards, as the game's code sites are named: the
// bytes of the instructions, with every operand that moves between builds
// (an absolute address, a call distance) left open as '?'.
//
// The sites are found by pattern rather than by a fixed address so that the
// DirectX 11 and the DirectX 9 executable share one table, and so that a hit
// count other than one refuses the site: a pattern that matches twice names
// nothing.
//
// Free of Windows dependencies; tests/PatternTest.cpp runs it natively.

constexpr UInt32 kMaxLength = 96;

struct Compiled {
	UInt8 bytes[kMaxLength] = {};
	bool wild[kMaxLength] = {};
	UInt32 length = 0;
	// The first byte that is not a wildcard: the scan looks for it and
	// compares the rest only there.
	UInt32 anchor = 0;
	bool valid = false;
};

inline int HexValue(char c) {
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

// "E8 ? ? ? ? 83 C4 18". '?' and '??' are one open byte each. Invalid when a
// token is not two hex digits, when the text is empty or longer than
// kMaxLength, or when every byte is open.
inline Compiled Compile(const char* text) {
	Compiled out;
	bool anchored = false;
	const char* p = text;
	while (*p != '\0') {
		while (*p == ' ') ++p;
		if (*p == '\0') break;
		if (out.length >= kMaxLength) return Compiled{};
		if (*p == '?') {
			++p;
			if (*p == '?') ++p;
			out.wild[out.length++] = true;
		} else {
			const int high = HexValue(p[0]);
			const int low = high < 0 ? -1 : HexValue(p[1]);
			if (low < 0) return Compiled{};
			if (!anchored) {
				out.anchor = out.length;
				anchored = true;
			}
			out.bytes[out.length++] = static_cast<UInt8>(high * 16 + low);
			p += 2;
		}
		if (*p != ' ' && *p != '\0') return Compiled{};
	}
	out.valid = anchored;
	if (!out.valid) return Compiled{};
	return out;
}

inline bool MatchesAt(const UInt8* data, const Compiled& pattern) {
	for (UInt32 i = 0; i < pattern.length; ++i) {
		if (!pattern.wild[i] && data[i] != pattern.bytes[i]) return false;
	}
	return true;
}

// Finds every position in data[0, size) the pattern matches at. Stores the
// first `capacity` offsets and returns the number of matches, counted up to
// capacity + 1: one more than asked for is enough to tell "as many as
// expected" from "ambiguous".
inline UInt32 FindAll(const UInt8* data, UInt32 size, const Compiled& pattern, UInt32* offsets,
                      UInt32 capacity) {
	if (!pattern.valid || pattern.length > size) return 0;
	const UInt8 anchorByte = pattern.bytes[pattern.anchor];
	const UInt32 last = size - pattern.length;
	UInt32 count = 0;
	for (UInt32 i = 0; i <= last; ++i) {
		if (data[i + pattern.anchor] != anchorByte) continue;
		if (!MatchesAt(data + i, pattern)) continue;
		if (count < capacity) offsets[count] = i;
		if (++count > capacity) break;
	}
	return count;
}

}  // namespace blvr::pattern
