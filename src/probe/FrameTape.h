#pragma once

#include "core/Types.h"

namespace blvr::probe {

// A short recording of what happens in a few frames, in order, across
// threads: the reconnaissance probes add an event at every site they watch
// while the tape runs, and the whole tape is written to the log afterwards.
// It answers what a table of counts cannot: what comes before what, and on
// which thread.
//
// Fixed size, no heap. Not thread-safe by itself; the probe that owns it
// holds a lock around every call.

constexpr UInt32 kTapeEvents = 8192;

struct TapeEvent {
	UInt32 kind = 0;
	UInt32 thread = 0;
	UInt32 microseconds = 0;  // since the tape started
	UInt32 a = 0, b = 0, c = 0, d = 0;
};

class FrameTape {
public:
	enum class State { Idle, Recording, Done };

	// Starts a recording that ends after `frames` frame ends.
	void Start(UInt32 frames) {
		m_count = 0;
		m_dropped = 0;
		m_framesLeft = frames;
		m_state = frames != 0 ? State::Recording : State::Idle;
	}

	// Adds an event while recording. Events past the tape's end are counted
	// as dropped.
	void Add(const TapeEvent& event) {
		if (m_state != State::Recording) {
			return;
		}
		if (m_count == kTapeEvents) {
			++m_dropped;
			return;
		}
		m_events[m_count++] = event;
	}

	// A frame has ended (the real Present). True when this was the
	// recording's last frame: the tape is Done and ready to be read.
	bool EndFrame() {
		if (m_state != State::Recording) {
			return false;
		}
		if (--m_framesLeft != 0) {
			return false;
		}
		m_state = State::Done;
		return true;
	}

	// After reading a Done tape: back to Idle, so another Start can follow.
	void Clear() {
		m_state = State::Idle;
		m_count = 0;
		m_dropped = 0;
	}

	State GetState() const { return m_state; }
	UInt32 Count() const { return m_count; }
	UInt32 Dropped() const { return m_dropped; }
	const TapeEvent& Event(UInt32 index) const { return m_events[index]; }

private:
	TapeEvent m_events[kTapeEvents];
	UInt32 m_count = 0;
	UInt32 m_dropped = 0;
	UInt32 m_framesLeft = 0;
	State m_state = State::Idle;
};

}  // namespace blvr::probe
