// Checks how a code site is found from its pattern (game/SiteResolve.h):
// unique and indexed matches, the offset, the second check, every refusal.

#include <cstdio>

#include "game/SiteResolve.h"

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

using namespace blvr::game;

constexpr UInt32 kBase = 0x00401000;

// Two functions that start alike and end with different returns, as the
// game's scene constructors do:
//   +0x00  55 8B EC 6A FF 68 11 11 11 11 ... C2 14 00
//   +0x10  55 8B EC 6A FF 68 22 22 22 22 ... C2 18 00
// and one unique instruction at +0x20.
const UInt8 kCode[] = {
	0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x11, 0x11, 0x11, 0x11, 0x90, 0x90, 0x90, 0xC2, 0x14, 0x00,
	0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x22, 0x22, 0x22, 0x22, 0x90, 0x90, 0x90, 0xC2, 0x18, 0x00,
	0xA1, 0x78, 0x56, 0x34, 0x12, 0xC3,
};
constexpr UInt32 kSize = sizeof(kCode);

SiteResult Resolve(const SiteSpec& spec) { return ResolveSite(spec, kCode, kSize, kBase); }

void TestFound() {
	std::printf("Found\n");
	SiteResult unique = Resolve({"unique", "A1 ? ? ? ? C3", 0, 1, 0, nullptr, 0});
	Check(unique.status == SiteStatus::Found && unique.address == kBase + 0x20, "a unique pattern gives its address");

	SiteResult first = Resolve({"first", "68 ? ? ? ? 90 90 90", -5, 2, 0, "C2 14 00", 13});
	Check(first.status == SiteStatus::Found && first.address == kBase, "the first of two, moved back to the entry");

	SiteResult second = Resolve({"second", "68 ? ? ? ? 90 90 90", -5, 2, 1, "C2 18 00", 13});
	Check(second.status == SiteStatus::Found && second.address == kBase + 0x10, "the second of two");
	Check(second.found == 2, "the number of matches is reported");
}

void TestRefused() {
	std::printf("Refused\n");
	Check(Resolve({"bad", "A1 ? ? ? ? C", 0, 1, 0, nullptr, 0}).status == SiteStatus::BadPattern, "a malformed pattern");
	Check(Resolve({"zero", "A1", 0, 0, 0, nullptr, 0}).status == SiteStatus::BadPattern, "zero expected matches");
	Check(Resolve({"index", "A1", 0, 1, 1, nullptr, 0}).status == SiteStatus::BadPattern, "an index past the matches");
	Check(Resolve({"many", "90", 0, 9, 0, nullptr, 0}).status == SiteStatus::BadPattern, "more matches than the table holds");
	Check(Resolve({"badcheck", "A1 ? ? ? ? C3", 0, 1, 0, "Z", 0}).status == SiteStatus::BadPattern, "a malformed check");

	SiteResult none = Resolve({"none", "DE AD BE EF", 0, 1, 0, nullptr, 0});
	Check(none.status == SiteStatus::NotFound && none.address == 0 && none.found == 0, "no match");

	SiteResult twoForOne = Resolve({"ambiguous", "55 8B EC 6A FF", 0, 1, 0, nullptr, 0});
	Check(twoForOne.status == SiteStatus::Ambiguous && twoForOne.address == 0, "two matches where one is expected");
	Check(twoForOne.found == 2, "counted one past the expectation");

	Check(Resolve({"fewer", "55 8B EC 6A FF", 0, 3, 0, nullptr, 0}).status == SiteStatus::Ambiguous,
	      "fewer matches than expected");

	Check(Resolve({"wrongret", "68 ? ? ? ? 90 90 90", -5, 2, 0, "C2 18 00", 13}).status == SiteStatus::CheckFailed,
	      "the second check sees other bytes");
	Check(Resolve({"checkpast", "A1 ? ? ? ? C3", 0, 1, 0, "C3 00", 5}).status == SiteStatus::CheckFailed,
	      "a check that would read past the code");
	Check(Resolve({"checkbefore", "55 8B EC 6A FF 68 11", 0, 1, 0, "90", -1}).status == SiteStatus::CheckFailed,
	      "a check before the code");

	Check(Resolve({"before", "55 8B EC 6A FF 68 11", -1, 1, 0, nullptr, 0}).status == SiteStatus::NotFound,
	      "an offset that leaves the code at the front");
	Check(Resolve({"after", "A1 ? ? ? ? C3", 6, 1, 0, nullptr, 0}).status == SiteStatus::NotFound,
	      "an offset that leaves the code at the end");
}

void TestAlternate() {
	std::printf("Alternate pattern\n");
	SiteResult second = Resolve({"alt", "DE AD BE EF", 0, 1, 0, nullptr, 0, "A1 ? ? ? ? C3"});
	Check(second.status == SiteStatus::Found && second.address == kBase + 0x20, "the alternate is taken when the pattern has no match");

	SiteResult first = Resolve({"first", "A1 ? ? ? ? C3", 0, 1, 0, nullptr, 0, "55 8B EC 6A FF 68 11"});
	Check(first.status == SiteStatus::Found && first.address == kBase + 0x20, "the pattern wins when it matches");

	SiteResult neither = Resolve({"neither", "DE AD BE EF", 0, 1, 0, nullptr, 0, "CA FE BA BE"});
	Check(neither.status == SiteStatus::NotFound && neither.address == 0, "neither matches: not found");

	SiteResult ambiguous = Resolve({"amb", "55 8B EC 6A FF", 0, 1, 0, nullptr, 0, "A1 ? ? ? ? C3"});
	Check(ambiguous.status == SiteStatus::Ambiguous, "an ambiguous pattern is not rescued by its alternate");

	SiteResult checked = Resolve({"chk", "DE AD", -5, 2, 1, "C2 18 00", 13, "68 ? ? ? ? 90 90 90"});
	Check(checked.status == SiteStatus::Found && checked.address == kBase + 0x10, "offset, index and check apply to the alternate too");

	SiteResult bad = Resolve({"bad", "DE AD", 0, 1, 0, nullptr, 0, "Z"});
	Check(bad.status == SiteStatus::BadPattern, "a malformed alternate");
}

void TestStatusText() {
	std::printf("Status text\n");
	const SiteStatus all[] = {SiteStatus::Found, SiteStatus::BadPattern, SiteStatus::NotFound,
	                          SiteStatus::Ambiguous, SiteStatus::CheckFailed};
	bool named = true;
	for (SiteStatus status : all) {
		named = named && SiteStatusText(status)[0] != '?';
	}
	Check(named, "every status has a text");
}

}  // namespace

int main() {
	TestFound();
	TestRefused();
	TestAlternate();
	TestStatusText();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
