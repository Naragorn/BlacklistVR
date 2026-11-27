// Checks the bookkeeping of the access watch (probe/AccessLedger.h): what a
// hit of the processor's debug registers means, and the table of who touched
// the watched field.

#include <cstdio>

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
	// Slot 0: local enable, writes, four bytes. Slot 1: local enable, reads
	// and writes, four bytes.
	Check(kWatchControl == 0x00FD0005u, "the control register arms a write slot and a read-or-write slot of four bytes");
	Check(KindOfHit(0x1) == AccessKind::Write && KindOfHit(0x3) == AccessKind::Write, "the write slot hit: a write (it hits the other slot too)");
	Check(KindOfHit(0x2) == AccessKind::Read, "only the read-or-write slot hit: a read");
	Check(KindOfHit(0x0) == AccessKind::None && KindOfHit(0x4000) == AccessKind::None && KindOfHit(0xC) == AccessKind::None,
	      "neither slot: not the watch's (a single step, another slot)");
	Check(HexValue("88") == 0x88 && HexValue("0x5DC") == 0x5DC && HexValue("0X1c") == 0x1C, "an offset in hexadecimal, with or without 0x");
	Check(HexValue("") == 0 && HexValue(nullptr) == 0 && HexValue("8G") == 0 && HexValue("123456789") == 0,
	      "nothing, a non-digit, more than 32 bits: 0");
}

void TestLedger() {
	std::printf("Who touched the field\n");
	AccessLedger ledger;
	const UInt32 callersA[kAccessCallers] = {0x1000, 0x2000, 0, 0};
	const UInt32 callersB[kAccessCallers] = {0x3000, 0, 0, 0};
	ledger.Record(0x401000, AccessKind::Write, 5, callersA);
	ledger.Record(0x402000, AccessKind::Read, 5, callersB);
	ledger.Record(0x401000, AccessKind::Write, 9, callersB);
	ledger.Record(0x401000, AccessKind::Read, 9, callersA);
	Check(ledger.Used() == 3, "a row per place and kind: the same place reading is another row");
	const AccessRow& first = ledger.Row(0);
	Check(first.where == 0x401000 && first.kind == AccessKind::Write && first.count == 2, "the write, counted twice");
	Check(first.order == 0 && first.firstValue == 5 && first.lastValue == 9, "its place in the order, the value after its first and last hit");
	Check(first.callers[0] == 0x1000 && first.callers[1] == 0x2000, "the callers of its first hit are kept");
	Check(ledger.Row(1).order == 1 && ledger.Row(2).order == 3, "the order counts every hit");
	Check(ledger.Hits() == 4 && ledger.Lost() == 0, "four hits, none lost");

	AccessLedger full;
	const UInt32 none[kAccessCallers] = {};
	for (UInt32 i = 0; i < kAccessRows + 3; ++i) {
		full.Record(0x500000 + i, AccessKind::Read, i, none);
	}
	Check(full.Used() == kAccessRows && full.Lost() == 3 && full.Hits() == kAccessRows + 3, "a full table counts what it could not keep");
	full.Record(0x500000, AccessKind::Read, 1, none);
	Check(full.Row(0).count == 2 && full.Lost() == 3, "a known place is still counted in a full table");
}

}  // namespace

int main() {
	TestRegisters();
	TestLedger();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
