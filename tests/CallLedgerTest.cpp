// Checks the caller table of the reconnaissance probes (probe/CallLedger.h).

#include <cstdio>

#include "probe/CallLedger.h"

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

using namespace blvr::probe;

void TestRecord() {
	std::printf("Record\n");
	CallLedger ledger;
	Check(ledger.Used() == 0 && ledger.Lost() == 0, "empty at first");

	ledger.Record(1, 0x5BBB6D, 100);
	ledger.Record(1, 0x5BBB6D, 100);
	ledger.Record(0, 0x5BC29F, 100);
	Check(ledger.Used() == 2, "one row per kind and caller");
	Check(ledger.Row(0).kind == 1 && ledger.Row(0).caller == 0x5BBB6D && ledger.Row(0).calls == 2, "calls are counted");
	Check(ledger.Row(1).calls == 1 && ledger.Row(1).thread == 100, "a second caller gets its own row");

	ledger.Record(0, 0x5BBB6D, 100);
	Check(ledger.Used() == 3, "the same caller with another kind is another row");

	ledger.Record(1, 0x5BBB6D, 200);
	Check(ledger.Row(0).thread == 200 && ledger.Row(0).threadChanges == 1, "a call from another thread is noticed");
	ledger.Record(1, 0x5BBB6D, 200);
	Check(ledger.Row(0).threadChanges == 1, "the same thread again is no change");
}

void TestReset() {
	std::printf("Reset\n");
	CallLedger ledger;
	ledger.Record(2, 0x1000, 1);
	ledger.Record(2, 0x1000, 2);
	ledger.Reset();
	Check(ledger.Used() == 1 && ledger.Row(0).calls == 0 && ledger.Row(0).threadChanges == 0,
	      "the row stays, its counts are zero");
	Check(ledger.Row(0).caller == 0x1000 && ledger.Row(0).thread == 2, "caller and last thread are kept");
	ledger.Record(2, 0x1000, 2);
	Check(ledger.Row(0).calls == 1, "counting starts again");
}

void TestFull() {
	std::printf("Full table\n");
	CallLedger ledger;
	for (UInt32 i = 0; i < kLedgerRows; ++i) {
		ledger.Record(0, 0x400000 + i, 1);
	}
	Check(ledger.Used() == kLedgerRows && ledger.Lost() == 0, "every row taken, nothing lost yet");
	ledger.Record(0, 0x500000, 1);
	ledger.Record(0, 0x500001, 1);
	Check(ledger.Used() == kLedgerRows && ledger.Lost() == 2, "callers past the table are counted as lost");
	ledger.Record(0, 0x400000, 1);
	Check(ledger.Row(0).calls == 2 && ledger.Lost() == 2, "a known caller is still counted when the table is full");
	ledger.Reset();
	Check(ledger.Lost() == 0, "the lost count starts again with a period");
}

}  // namespace

int main() {
	TestRecord();
	TestReset();
	TestFull();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
