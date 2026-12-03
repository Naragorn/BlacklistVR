#pragma once

#include "core/Types.h"
#include "probe/ValueSearch.h"

namespace blvr::probe {

// The access watch asks the processor who touches up to four fields of the
// game's memory: its debug registers stop the thread after every instruction
// that reads or writes one of them. This is the bookkeeping - what is
// watched, what a stop means and the table of the places seen.
// probe/AccessWatch.cpp arms the registers.
//
// Every slot stops on reads and writes (the processor has no "reads only");
// whether a stop was a write is told by the field's value: changed since the
// slot's last stop, or not. A write of the value that was there counts as a
// read.
//
// A fixed table and no heap: Record runs inside an exception handler.
//
// Pure; tests/AccessLedgerTest.cpp.

constexpr UInt32 kWatchSlots = 4;

// DR7 for the first `slots` slots: each one's local enable (bits 0, 2, 4, 6)
// and RW=11, LEN=11 - reads and writes, four bytes (bits 16..19 and up).
inline UInt32 WatchControl(UInt32 slots) {
	UInt32 control = 0;
	for (UInt32 slot = 0; slot < slots && slot < kWatchSlots; ++slot) {
		control |= (1u << (slot * 2)) | (0xFu << (16 + slot * 4));
	}
	return control;
}

// The slot a stop's status register (DR6) names, or -1.
inline SInt32 SlotOfHit(UInt32 status) {
	for (UInt32 slot = 0; slot < kWatchSlots; ++slot) {
		if ((status & (1u << slot)) != 0) {
			return static_cast<SInt32>(slot);
		}
	}
	return -1;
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

// Whose field: the player's camera object, the camera's actor, the player's
// controller, the player's figure (the actor the view is rendered for), or a
// place the value search found (probe/ValueSearch.h) - `index` says which of
// them.
enum class WatchHolder : UInt8 { Camera, Actor, Controller, Figure, Found };

struct WatchTarget {
	WatchHolder holder = WatchHolder::Camera;
	UInt32 offset = 0;
	UInt32 index = 0;
};

inline const char* HolderName(WatchHolder holder) {
	switch (holder) {
	case WatchHolder::Camera: return "camera";
	case WatchHolder::Actor: return "actor";
	case WatchHolder::Controller: return "controller";
	case WatchHolder::Figure: return "figure";
	case WatchHolder::Found: return "found";
	}
	return "?";
}

// The holder's name for the log, a place found with its number: "camera",
// "found3".
inline const char* TargetName(const WatchTarget& target, char* out, UInt32 size) {
	if (size == 0) {
		return "";
	}
	const char* holder = HolderName(target.holder);
	UInt32 n = 0;
	for (; holder[n] != '\0' && n + 1 < size; ++n) {
		out[n] = holder[n];
	}
	if (target.holder == WatchHolder::Found) {
		char digits[10];
		UInt32 count = 0;
		UInt32 value = target.index;
		do {
			digits[count++] = static_cast<char>('0' + value % 10);
			value /= 10;
		} while (value != 0 && count < sizeof(digits));
		while (count != 0 && n + 1 < size) {
			out[n++] = digits[--count];
		}
	}
	out[n] = '\0';
	return out;
}

// "found", "found3": a place found and which of them (below the places the
// search keeps); false for any other name.
inline bool ParseFound(const char* name, UInt32& index) {
	const char* known = "found";
	UInt32 i = 0;
	while (known[i] != '\0' && known[i] == name[i]) {
		++i;
	}
	if (known[i] != '\0') {
		return false;
	}
	UInt32 value = 0;
	UInt32 digits = 0;
	for (const char* at = name + i; *at != '\0'; ++at, ++digits) {
		if (*at < '0' || *at > '9' || digits == 2) {
			return false;
		}
		value = value * 10 + static_cast<UInt32>(*at - '0');
	}
	if (value >= kSearchMatches) {
		return false;
	}
	index = value;
	return true;
}

// "camera+1534, figure+AC, found1+4" as targets: a holder's name ("found" for
// the first place found, "found1" for the second, up to "found63"), a plus, an
// offset in hexadecimal, separated by commas. What is not that is left out, as
// is a fifth field. Returns how many were taken.
inline UInt32 ParseWatch(const char* text, WatchTarget* targets) {
	UInt32 count = 0;
	if (text == nullptr) {
		return 0;
	}
	const char* at = text;
	while (*at != '\0' && count < kWatchSlots) {
		char name[16];
		char offset[16];
		UInt32 nameLength = 0, offsetLength = 0;
		bool plus = false;
		for (; *at != '\0' && *at != ','; ++at) {
			if (*at == ' ' || *at == '\t') {
				continue;
			}
			if (*at == '+' && !plus) {
				plus = true;
			} else if (!plus && nameLength + 1 < sizeof(name)) {
				name[nameLength++] = (*at >= 'A' && *at <= 'Z') ? static_cast<char>(*at - 'A' + 'a') : *at;
			} else if (plus && offsetLength + 1 < sizeof(offset)) {
				offset[offsetLength++] = *at;
			}
		}
		if (*at == ',') {
			++at;
		}
		name[nameLength] = '\0';
		offset[offsetLength] = '\0';
		UInt32 index = 0;
		if (plus && offsetLength != 0 && ParseFound(name, index)) {
			targets[count].holder = WatchHolder::Found;
			targets[count].offset = HexValue(offset);
			targets[count].index = index;
			++count;
			continue;
		}
		const WatchHolder holders[4] = {WatchHolder::Camera, WatchHolder::Actor, WatchHolder::Controller, WatchHolder::Figure};
		for (const WatchHolder holder : holders) {
			const char* known = HolderName(holder);
			UInt32 i = 0;
			while (known[i] != '\0' && known[i] == name[i]) {
				++i;
			}
			if (known[i] == '\0' && name[i] == '\0' && plus && offsetLength != 0) {
				targets[count].holder = holder;
				targets[count].offset = HexValue(offset);
				targets[count].index = 0;
				++count;
				break;
			}
		}
	}
	return count;
}

// Whether the watch ends with the tick just counted: its ticks are used up
// (each call takes one; none asked for ends it at the first), or the clock has
// come to the moment it was to end at, where one was set. The clock is
// GetTickCount's, which turns over every 49 days.
inline bool WatchEndsNow(UInt32& ticksLeft, UInt32 now, UInt32 endAt, bool hasEnd) {
	if (hasEnd && now - endAt < 0x80000000u) {
		return true;
	}
	if (ticksLeft == 0) {
		return true;
	}
	return --ticksLeft == 0;
}

constexpr UInt32 kAccessRows = 96;
constexpr UInt32 kAccessCallers = 4;

struct AccessRow {
	UInt32 slot = 0;
	UInt32 where = 0;       // the address AFTER the instruction that touched the field
	UInt32 count = 0;
	UInt32 changes = 0;     // how many of its hits left the field with another value
	UInt32 order = 0;       // which hit of the watch its first one was
	UInt32 firstTick = 0;   // the watch's tick of its first hit
	UInt32 lastTick = 0;    // and of its last
	UInt32 firstValue = 0;  // the field after its first hit
	UInt32 lastValue = 0;   // and after its last
	UInt32 callers[kAccessCallers] = {};  // return addresses up the stack at its first hit
};

class AccessLedger {
public:
	void Record(UInt32 slot, UInt32 where, bool changed, UInt32 value, UInt32 tick, const UInt32* callers) {
		const UInt32 order = m_hits++;
		for (UInt32 i = 0; i < m_used; ++i) {
			AccessRow& row = m_rows[i];
			if (row.slot == slot && row.where == where) {
				++row.count;
				row.changes += changed ? 1 : 0;
				row.lastValue = value;
				row.lastTick = tick;
				return;
			}
		}
		if (m_used == kAccessRows) {
			++m_lost;
			return;
		}
		AccessRow& row = m_rows[m_used++];
		row.slot = slot;
		row.where = where;
		row.count = 1;
		row.changes = changed ? 1 : 0;
		row.order = order;
		row.firstTick = row.lastTick = tick;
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
