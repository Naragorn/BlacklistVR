// Checks the byte-pattern compiler and scanner the game's code sites are found
// with (core/Pattern.h). Runs natively: pure byte work.

#include <cstdio>

#include "core/Pattern.h"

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

using namespace blvr::pattern;

void TestCompile() {
	std::printf("Compile\n");
	const Compiled plain = Compile("55 8B EC");
	Check(plain.valid && plain.length == 3 && plain.anchor == 0, "three bytes, anchored at the first");
	Check(plain.bytes[0] == 0x55 && plain.bytes[1] == 0x8B && plain.bytes[2] == 0xEC, "the bytes as written");

	const Compiled open = Compile("? ?? e8 ? ? ? ? 83");
	Check(open.valid && open.length == 8, "both wildcard spellings count one byte");
	Check(open.wild[0] && open.wild[1] && !open.wild[2] && open.wild[3] && !open.wild[7], "the open bytes are marked");
	Check(open.anchor == 2 && open.bytes[2] == 0xE8, "anchored at the first fixed byte, lower case accepted");

	Check(Compile("  55   8B ").valid && Compile("  55   8B ").length == 2, "extra blanks are skipped");
	Check(!Compile("").valid, "an empty pattern is refused");
	Check(!Compile("? ? ?").valid, "a pattern of wildcards only is refused");
	Check(!Compile("5").valid, "a single digit is refused");
	Check(!Compile("55 8G").valid, "a non-hex digit is refused");
	Check(!Compile("558B").valid, "bytes run together are refused");

	char tooLong[kMaxLength * 3 + 8];
	UInt32 at = 0;
	for (UInt32 i = 0; i < kMaxLength + 1; ++i) {
		tooLong[at++] = '9';
		tooLong[at++] = '0';
		tooLong[at++] = ' ';
	}
	tooLong[at] = '\0';
	Check(!Compile(tooLong).valid, "a pattern past the maximum length is refused");
	tooLong[kMaxLength * 3 - 1] = '\0';
	Check(Compile(tooLong).valid && Compile(tooLong).length == kMaxLength, "the maximum length itself is taken");
}

void TestFindAll() {
	std::printf("FindAll\n");
	const UInt8 data[] = {0x90, 0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x55, 0x8B, 0xEC, 0x83};
	const UInt32 size = sizeof(data);
	UInt32 at[4] = {99, 99, 99, 99};

	Check(FindAll(data, size, Compile("55 8B EC 6A"), at, 4) == 1 && at[0] == 1, "a unique match and its offset");

	Check(FindAll(data, size, Compile("55 8B EC"), at, 4) == 2 && at[0] == 1 && at[1] == 6,
	      "two matches, both offsets in order");

	at[0] = at[1] = 99;
	Check(FindAll(data, size, Compile("55 8B EC"), at, 1) == 2 && at[0] == 1 && at[1] == 99,
	      "one more than the capacity is counted, none stored past it");

	const UInt8 many[] = {0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA};
	Check(FindAll(many, sizeof(many), Compile("AA"), at, 2) == 3, "the count stops at capacity + 1");

	Check(FindAll(data, size, Compile("? 8B EC 83"), at, 4) == 1 && at[0] == 6, "a leading wildcard matches any byte");
	Check(FindAll(data, size, Compile("EC 83"), at, 4) == 1 && at[0] == 8, "a match at the very end");
	Check(FindAll(data, size, Compile("EC 83 00"), at, 4) == 0, "no read past the end of the data");
	Check(FindAll(data, size, Compile("DE AD"), at, 4) == 0, "no match");
	Check(FindAll(data, 2, Compile("55 8B EC"), at, 4) == 0, "a pattern longer than the data");
	Check(FindAll(data, size, Compiled{}, at, 4) == 0, "an invalid pattern matches nothing");
}

}  // namespace

int main() {
	TestCompile();
	TestFindAll();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
