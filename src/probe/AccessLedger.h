#pragma once

#include "core/Types.h"

namespace blvr::probe {

// The access watch asks the processor who touches four bytes of the game's
// memory: its debug registers stop the thread after every instruction that
// writes or reads them. This is the bookkeeping - what a stop means and the
// table of the places seen. probe/AccessWatch.cpp arms the registers.
//
// Two slots watch the same address: slot 0 stops on writes, slot 1 on reads
// and writes (the processor has no "reads only"). A stop with slot 0 in the
// status register is a write, one with slot 1 alone a read.
//
// A fixed table and no heap: Record runs inside an exception handler.
//
// Pure; tests/AccessLedgerTest.cpp.

// DR7: L0 and L1 (bits 0 and 2); slot 0 RW=01 LEN=11 (bits 16..19), slot 1
// RW=11 LEN=11 (bits 20..23).
constexpr UInt32 kWatchControl = 0x00FD0005u;

enum class AccessKind : UInt8 { None, Read, Write };

// What a stop's status register (DR6) says.
inline AccessKind KindOfHit(UInt32 status) {
	if ((status & 0x1u) != 0) {
		return AccessKind::Write;
	}
	return (status & 0x2u) != 0 ? AccessKind::Read : AccessKind::None;
}

// A hexadecimal number of the settings file ("88", "0x5DC"); 0 for anything
// else.
inline UInt32 HexValue(const char* text) {
	if (text == nullptr) {
		return 0;
	}
	if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
		text += 2;
	}
	UInt32 value = 0;
	UInt32 digits = 0;
	for (; *text != '\0'; ++text, ++digits) {
		const char c = *text;
		const int digit = c >= '0' && c <= '9'   ? c - '0'
		                  : c >= 'a' && c <= 'f' ? c - 'a' + 10
		                  : c >= 'A' && c <= 'F' ? c - 'A' + 10
		                                         : -1;
		if (digit < 0 || digits == 8) {
			return 0;
		}
		value = value * 16 + static_cast<UInt32>(digit);
	}
	return value;
}

constexpr UInt32 kAccessRows = 64;
constexpr UInt32 kAccessCallers = 4;

struct AccessRow {
	UInt32 where = 0;  // the address AFTER the instruction that touched the field
	AccessKind kind = AccessKind::None;
	UInt32 count = 0;
	UInt32 order = 0;       // which hit of the watch its first one was
	UInt32 firstValue = 0;  // the field after its first hit
	UInt32 lastValue = 0;   // and after its last
	UInt32 callers[kAccessCallers] = {};  // return addresses up the stack at its first hit
};

class AccessLedger {
public:
	void Record(UInt32 where, AccessKind kind, UInt32 value, const UInt32* callers) {
		const UInt32 order = m_hits++;
		for (UInt32 i = 0; i < m_used; ++i) {
			AccessRow& row = m_rows[i];
			if (row.where == where && row.kind == kind) {
				++row.count;
				row.lastValue = value;
				return;
			}
		}
		if (m_used == kAccessRows) {
			++m_lost;
			return;
		}
		AccessRow& row = m_rows[m_used++];
		row.where = where;
		row.kind = kind;
		row.count = 1;
		row.order = order;
		row.firstValue = row.lastValue = value;
		for (UInt32 i = 0; i < kAccessCallers; ++i) {
			row.callers[i] = callers[i];
		}
	}

	UInt32 Used() const { return m_used; }
	UInt32 Hits() const { return m_hits; }
	UInt32 Lost() const { return m_lost; }
	const AccessRow& Row(UInt32 index) const { return m_rows[index]; }

private:
	AccessRow m_rows[kAccessRows];
	UInt32 m_used = 0;
	UInt32 m_hits = 0;
	UInt32 m_lost = 0;
};

}  // namespace blvr::probe
