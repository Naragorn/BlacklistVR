// Checks the value search of the access watch (probe/ValueSearch.h): the
// numbers asked for, and where in a piece of memory they stand in a run.

#include <cstdio>
#include <cstring>

#include "probe/ValueSearch.h"

namespace {

using namespace blvr;
using namespace blvr::probe;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

void Put(UInt8* memory, UInt32 offset, SInt32 value) {
	std::memcpy(memory + offset, &value, sizeof(value));
}

void TestValues() {
	std::printf("The numbers asked for\n");
	SInt32 values[kSearchValues] = {};
	Check(ParseValues("12,23", values) == 2 && values[0] == 12 && values[1] == 23, "two numbers");
	Check(ParseValues(" 12 , -1,23 ", values) == 3 && values[1] == -1 && values[2] == 23, "spaces, and a negative one");
	Check(ParseValues("2147483647,-2147483648", values) == 2 && values[0] == 2147483647 && values[1] == -2147483647 - 1,
	      "the largest and the smallest 32-bit number");
	Check(ParseValues("", values) == 0 && ParseValues(nullptr, values) == 0 && ParseValues(" ", values) == 0, "nothing: none");
	Check(ParseValues("12,,23", values) == 0 && ParseValues("12,", values) == 0 && ParseValues(",12", values) == 0,
	      "an empty place: none at all");
	Check(ParseValues("12,x", values) == 0 && ParseValues("0x0C", values) == 0 && ParseValues("1 2", values) == 0 &&
	          ParseValues("-", values) == 0 && ParseValues("+5", values) == 0,
	      "what is not a decimal number: none at all");
	Check(ParseValues("2147483648", values) == 0 && ParseValues("-2147483649", values) == 0 &&
	          ParseValues("99999999999", values) == 0,
	      "more than 32 bits: none at all");
	Check(ParseValues("1,2,3,4,5,6,7,8", values) == kSearchValues && values[7] == 8, "eight numbers");
	Check(ParseValues("1,2,3,4,5,6,7,8,9", values) == 0, "a ninth number: none at all");
}

void TestRun() {
	std::printf("Where the run stands\n");
	UInt8 memory[64];
	std::memset(memory, 0x77, sizeof(memory));
	Put(memory, 8, 12);
	Put(memory, 12, 23);
	Put(memory, 40, 12);
	Put(memory, 44, 23);
	Put(memory, 21, 12);  // the same run off the four-byte grid
	Put(memory, 25, 23);
	const SInt32 values[2] = {12, 23};
	SearchResult result;
	Check(result.kept == 0 && result.total == 0, "nothing found before a search");
	FindRun(memory, sizeof(memory), 0x10000, values, 2, result);
	Check(result.total == 2 && result.kept == 2, "two places on the grid; off it is not one");
	Check(result.address[0] == 0x10008 && result.address[1] == 0x10028, "where they stand, in order");

	FindRun(memory, sizeof(memory), 0x20000, values, 2, result);
	Check(result.total == 4 && result.address[2] == 0x20008 && result.address[3] == 0x20028,
	      "a second piece of memory adds to what was found");

	SearchResult first;
	const SInt32 alone[1] = {12};
	FindRun(memory, sizeof(memory), 0, alone, 1, first);
	Check(first.total == 2, "a run of one number");

	SearchResult cut;
	UInt8 end[8];
	std::memset(end, 0, sizeof(end));
	Put(end, 4, 12);
	FindRun(end, sizeof(end), 0, values, 2, cut);
	Check(cut.total == 0, "a run that would go on past the end is not there");

	SearchResult none;
	FindRun(memory, sizeof(memory), 0, values, 0, none);
	FindRun(memory, 3, 0, alone, 1, none);
	FindRun(nullptr, 64, 0, values, 2, none);
	Check(none.total == 0, "no numbers, too little memory, no memory: nothing");

	SearchResult many;
	UInt8 zeros[4 * (kSearchMatches + 4)];
	std::memset(zeros, 0, sizeof(zeros));
	const SInt32 zero[1] = {0};
	FindRun(zeros, sizeof(zeros), 0x1000, zero, 1, many);
	Check(many.total == kSearchMatches + 4 && many.kept == kSearchMatches, "past the places kept, the rest is counted");
	Check(many.address[kSearchMatches - 1] == 0x1000 + 4 * (kSearchMatches - 1), "the first ones are kept");
}

void TestAgain() {
	std::printf("A search made again on the places found\n");
	UInt8 word[8];
	Put(word, 0, 9);
	Put(word, 4, 23);
	const SInt32 now[2] = {9, 23};
	const SInt32 before[2] = {12, 23};
	Check(HoldsRun(word, now, 2) && !HoldsRun(word, before, 2), "a run is told by every one of its numbers");
	Check(HoldsRun(word, now, 1) && !HoldsRun(word, now, 0) && !HoldsRun(nullptr, now, 2), "one number; none; no memory");

	SearchResult found;
	found.address[0] = 0x100;
	found.address[1] = 0x200;
	found.address[2] = 0x300;
	found.kept = 3;
	found.total = 30;
	KeepPlaces(found, [](UInt32 address) { return address != 0x200; });
	Check(found.kept == 2 && found.address[0] == 0x100 && found.address[1] == 0x300, "those that hold the run now stay, in order");
	Check(found.total == 2, "and are all that is found now");
	KeepPlaces(found, [](UInt32) { return false; });
	Check(found.kept == 0 && found.total == 0, "none holds it: nothing found");
}

}  // namespace

int main() {
	TestValues();
	TestRun();
	TestAgain();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
