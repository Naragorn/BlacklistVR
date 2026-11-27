#pragma once

#include "core/Pattern.h"
#include "core/Types.h"

namespace blvr::game {

// How one code site of the game is found (the table is game/Sites.h).
//
// A site is named by a byte pattern rather than an address, so one table
// serves Blacklist_DX11_game.exe and Blacklist_game.exe. A pattern for a
// function BlacklistVR detours starts after the entry's first five bytes
// (offset -5): another plugin's jump may already stand there, and the site
// has to be found either way.
struct SiteSpec {
	const char* name;
	const char* pattern;
	// Added to a match's address to get the site's address.
	SInt32 offset;
	// How many matches the pattern must have in the executable's code, and
	// which of them (in address order) is the site. Several sites can share
	// one pattern: the four camera scene constructors start alike.
	UInt8 matches;
	UInt8 index;
	// A second look at the site, or nullptr: bytes that must stand at
	// site + checkOffset (the constructor's own "ret 14h", say).
	const char* check;
	SInt32 checkOffset;
	// Another pattern for the same site, or nullptr: tried when `pattern` has
	// no match at all. For a function the two executables compiled
	// differently (the DirectX 9 one keeps a stack cookie the other lacks).
	const char* alternate = nullptr;
};

enum class SiteStatus { Found, BadPattern, NotFound, Ambiguous, CheckFailed };

struct SiteResult {
	SiteStatus status = SiteStatus::NotFound;
	UInt32 address = 0;
	// How many matches the pattern had (counted up to matches + 1).
	UInt32 found = 0;
};

inline const char* SiteStatusText(SiteStatus status) {
	switch (status) {
	case SiteStatus::Found: return "found";
	case SiteStatus::BadPattern: return "the pattern is malformed";
	case SiteStatus::NotFound: return "no match";
	case SiteStatus::Ambiguous: return "another number of matches than expected";
	case SiteStatus::CheckFailed: return "the second check's bytes differ";
	}
	return "?";
}

constexpr UInt32 kMaxSiteMatches = 8;

inline SiteResult ResolveWith(const SiteSpec& spec, const char* text, const UInt8* code, UInt32 size, UInt32 base) {
	SiteResult result;
	const pattern::Compiled compiled = pattern::Compile(text);
	if (!compiled.valid || spec.matches == 0 || spec.matches > kMaxSiteMatches ||
	    spec.index >= spec.matches) {
		result.status = SiteStatus::BadPattern;
		return result;
	}
	UInt32 offsets[kMaxSiteMatches];
	result.found = pattern::FindAll(code, size, compiled, offsets, spec.matches);
	if (result.found == 0) {
		result.status = SiteStatus::NotFound;
		return result;
	}
	if (result.found != spec.matches) {
		result.status = SiteStatus::Ambiguous;
		return result;
	}
	const long long site = static_cast<long long>(offsets[spec.index]) + spec.offset;
	if (site < 0 || site >= size) {
		result.status = SiteStatus::NotFound;
		return result;
	}
	if (spec.check != nullptr) {
		const pattern::Compiled check = pattern::Compile(spec.check);
		const long long at = site + spec.checkOffset;
		if (!check.valid) {
			result.status = SiteStatus::BadPattern;
			return result;
		}
		if (at < 0 || at + check.length > size || !pattern::MatchesAt(code + at, check)) {
			result.status = SiteStatus::CheckFailed;
			return result;
		}
	}
	result.status = SiteStatus::Found;
	result.address = base + static_cast<UInt32>(site);
	return result;
}

// code: the executable's code section as it lies in memory; base: its
// address. Nothing outside [code, code + size) is read.
inline SiteResult ResolveSite(const SiteSpec& spec, const UInt8* code, UInt32 size, UInt32 base) {
	const SiteResult first = ResolveWith(spec, spec.pattern, code, size, base);
	if (first.status != SiteStatus::NotFound || first.found != 0 || spec.alternate == nullptr) {
		return first;
	}
	return ResolveWith(spec, spec.alternate, code, size, base);
}

}  // namespace blvr::game
