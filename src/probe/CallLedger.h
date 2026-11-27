#pragma once

#include "core/Types.h"

namespace blvr::probe {

// Counts calls by who made them. The reconnaissance probes use it to answer
// "which of the game's code builds a camera scene, how often a frame, on
// which thread" before anything is changed: a row per (kind, caller), with
// the number of calls since the last report and the thread seen last.
//
// A fixed table and no heap: the probe runs inside the game's render path.
// When the table is full further callers are counted as lost, never dropped
// silently.
//
// Not thread-safe by itself; the probe that owns it holds a lock.

constexpr UInt32 kLedgerRows = 48;

struct LedgerRow {
	UInt32 kind = 0;
	UInt32 caller = 0;
	UInt32 calls = 0;        // since the last Reset
	UInt32 thread = 0;       // the thread of the last call
	UInt32 threadChanges = 0;  // how often a call came from another thread than the one before
};

class CallLedger {
public:
	void Record(UInt32 kind, UInt32 caller, UInt32 thread) {
		for (UInt32 i = 0; i < m_used; ++i) {
			LedgerRow& row = m_rows[i];
			if (row.kind == kind && row.caller == caller) {
				++row.calls;
				if (row.thread != thread) {
					++row.threadChanges;
					row.thread = thread;
				}
				return;
			}
		}
		if (m_used == kLedgerRows) {
			++m_lost;
			return;
		}
		LedgerRow& row = m_rows[m_used++];
		row.kind = kind;
		row.caller = caller;
		row.calls = 1;
		row.thread = thread;
		row.threadChanges = 0;
	}

	// Starts a new counting period: the rows stay (their callers are known),
	// the counts go back to zero.
	void Reset() {
		for (UInt32 i = 0; i < m_used; ++i) {
			m_rows[i].calls = 0;
			m_rows[i].threadChanges = 0;
		}
		m_lost = 0;
	}

	UInt32 Used() const { return m_used; }
	UInt32 Lost() const { return m_lost; }
	const LedgerRow& Row(UInt32 index) const { return m_rows[index]; }

private:
	LedgerRow m_rows[kLedgerRows];
	UInt32 m_used = 0;
	UInt32 m_lost = 0;
};

}  // namespace blvr::probe
