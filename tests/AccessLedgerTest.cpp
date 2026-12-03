// Checks the bookkeeping of the access watch (probe/AccessLedger.h): what is
// watched, what a stop of the processor's debug registers means, and the
// table of who touched the watched fields.

#include <cstdio>
#include <cstring>

#include "probe/AccessLedger.h"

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

void TestRegisters() {
	std::printf("The debug registers\n");
	// A slot: its local enable, and "reads and writes, four bytes".
	Check(WatchControl(1) == 0x000F0001u, "one field: the first slot");
	Check(WatchControl(2) == 0x00FF0005u, "two fields: the first two slots");
	Check(WatchControl(4) == 0xFFFF0055u, "four fields: all four");
	Check(WatchControl(0) == 0 && WatchControl(9) == 0xFFFF0055u, "none arms nothing; more than four is four");
	Check(SlotOfHit(0x1) == 0 && SlotOfHit(0x2) == 1 && SlotOfHit(0x4) == 2 && SlotOfHit(0x8) == 3, "the status register names the slot");
	Check(SlotOfHit(0x6) == 1, "two at once: the lower one");
	Check(SlotOfHit(0x0) == -1 && SlotOfHit(0x4000) == -1, "no slot: not the watch's (a single step)");
	Check(HexValue("88") == 0x88 && HexValue("0x5DC") == 0x5DC && HexValue("0X1c") == 0x1C, "an offset in hexadecimal, with or without 0x");
	Check(HexValue("") == 0 && HexValue(nullptr) == 0 && HexValue("8G") == 0 && HexValue("123456789") == 0,
	      "nothing, a non-digit, more than 32 bits: 0");
}

void TestTargets() {
	std::printf("What is watched\n");
	WatchTarget targets[kWatchSlots];
	Check(ParseWatch("camera+1534", targets) == 1 && targets[0].holder == WatchHolder::Camera && targets[0].offset == 0x1534,
	      "one field of the camera object");
	Check(ParseWatch("camera+70, actor+AC,controller+0x5DC ,figure+ac", targets) == 4, "four fields, spaces or not");
	Check(targets[1].holder == WatchHolder::Actor && targets[1].offset == 0xAC, "the camera's actor");
	Check(targets[2].holder == WatchHolder::Controller && targets[2].offset == 0x5DC, "the controller");
	Check(targets[3].holder == WatchHolder::Figure && targets[3].offset == 0xAC, "the player's figure");
	Check(ParseWatch("camera+70,camera+74,camera+78,camera+7C,camera+80", targets) == 4, "a fifth field is left out");
	Check(ParseWatch("camera+70,moon+4,figure+AC", targets) == 2 && targets[1].holder == WatchHolder::Figure,
	      "an unknown holder is left out, the rest stays");
	Check(ParseWatch("camera", targets) == 0 && ParseWatch("", targets) == 0 && ParseWatch(nullptr, targets) == 0,
	      "no offset, nothing: nothing is watched");
	Check(ParseWatch("camera+0", targets) == 1 && targets[0].offset == 0, "an offset of nothing is the object's start");

	// A place the value search found (probe/ValueSearch.h): which of them, and
	// an offset from it.
	Check(ParseWatch("found+0", targets) == 1 && targets[0].holder == WatchHolder::Found && targets[0].index == 0 &&
	          targets[0].offset == 0,
	      "the first place found");
	Check(ParseWatch("found1+4, FOUND15+0,camera+70", targets) == 3 && targets[0].index == 1 && targets[0].offset == 4 &&
	          targets[1].holder == WatchHolder::Found && targets[1].index == 15 && targets[2].holder == WatchHolder::Camera &&
	          targets[2].index == 0,
	      "the second and the sixteenth place, beside a field of the camera");
	Check(ParseWatch("found63+0", targets) == 1 && targets[0].index == 63, "the last place kept");
	Check(ParseWatch("found64+0,found100+0,foundx+0,found-1+0,found1", targets) == 0,
	      "a place past those kept, or no number: left out");
	char name[16];
	WatchTarget target;
	target.holder = WatchHolder::Found;
	target.index = 12;
	Check(std::strcmp(TargetName(target, name, sizeof(name)), "found12") == 0, "the name of a place found carries its number");
	target.holder = WatchHolder::Figure;
	Check(std::strcmp(TargetName(target, name, sizeof(name)), "figure") == 0, "another's is its holder's");
}

void TestEnd() {
	std::printf("When the watch ends\n");
	UInt32 left = 2;
	Check(!WatchEndsNow(left, 1000, 0, false) && left == 1, "a tick of two: one left");
	Check(WatchEndsNow(left, 1016, 0, false) && left == 0, "the last tick ends it");
	left = 500;
	Check(!WatchEndsNow(left, 64000, 66000, true) && left == 499, "before the second it ends at: on");
	Check(WatchEndsNow(left, 66000, 66000, true), "at that second: over, ticks left or not");
	Check(WatchEndsNow(left, 66017, 66000, true), "past it: over");
	left = 500;
	Check(!WatchEndsNow(left, 0xFFFFFF00u, 0x100u, true), "the clock about to turn over: not yet");
	Check(WatchEndsNow(left, 0x200u, 0x100u, true), "turned over and past it: over");
	left = 0;
	Check(WatchEndsNow(left, 1000, 0, false), "no ticks asked for: the first tick ends it");
}

void TestLedger() {
	std::printf("Who touched the fields\n");
	AccessLedger ledger;
	const UInt32 callersA[kAccessCallers] = {0x1000, 0x2000, 0, 0};
	const UInt32 callersB[kAccessCallers] = {0x3000, 0, 0, 0};
	ledger.Record(0, 0x401000, true, 5, 7, callersA);
	ledger.Record(0, 0x402000, false, 5, 7, callersB);
	ledger.Record(0, 0x401000, true, 9, 8, callersB);
	ledger.Record(1, 0x401000, false, 9, 8, callersA);
	Check(ledger.Used() == 3, "a row per field and place: the same place at another field is another row");
	const AccessRow& first = ledger.Row(0);
	Check(first.slot == 0 && first.where == 0x401000 && first.count == 2 && first.changes == 2, "the first place: two hits, both changed the field");
	Check(first.order == 0 && first.firstTick == 7 && first.lastTick == 8, "its place in the order, its first and last tick");
	Check(first.firstValue == 5 && first.lastValue == 9, "the field after its first and last hit");
	Check(first.callers[0] == 0x1000 && first.callers[1] == 0x2000, "the callers of its first hit are kept");
	Check(ledger.Row(1).changes == 0 && ledger.Row(1).order == 1 && ledger.Row(2).order == 3, "a reader changes nothing; the order counts every hit");
	Check(ledger.Hits() == 4 && ledger.Lost() == 0, "four hits, none lost");

	AccessLedger full;
	const UInt32 none[kAccessCallers] = {};
	for (UInt32 i = 0; i < kAccessRows + 3; ++i) {
		full.Record(0, 0x500000 + i, false, i, 1, none);
	}
	Check(full.Used() == kAccessRows && full.Lost() == 3 && full.Hits() == kAccessRows + 3, "a full table counts what it could not keep");
	full.Record(0, 0x500000, false, 1, 2, none);
	Check(full.Row(0).count == 2 && full.Lost() == 3, "a known place is still counted in a full table");
}

}  // namespace

int main() {
	TestRegisters();
	TestTargets();
	TestEnd();
	TestLedger();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
