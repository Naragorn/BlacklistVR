#pragma once

#include "core/Types.h"
#include "vr/EyeFrame.h"

namespace blvr::vr {

// The part of the game's video options that says what its frame is: the
// window mode, and a size for each of the three modes (0 windowed, 1
// exclusive fullscreen, 2 borderless). The options are one block
// (game/EngineLayout.h, kVideoOptions...); the game applies a block, keeps
// the applied one, and writes it to videoSettings.ini.
//
// While VR runs the frame is the headset's (vr/EyeFrame.h), in a window, and
// the game itself has to hold that as its choice: a frame merely forced on
// it where the resolution is set leaves the game wanting something else, and
// it - and the Fusion Mod's "fullscreen at startup" - then keeps asking for
// fullscreen (measured 2026-11-27: Alt+Enter every 100 ms, the start screen
// never left). So the options are the headset's for the session:
//   - a block on its way to be applied gets the headset's frame;
//   - the player's own choice is the first block's, as it came from disk;
//   - a block on its way to disk gets the player's choice back.
// The player's window mode and resolutions are neither changed by a VR
// session nor changeable in one.
//
// Pure; tests/FrameOptionsTest.cpp.

constexpr UInt32 kFrameModes = 3;

struct FrameChoice {
	SInt32 mode = 0;
	SInt32 width[kFrameModes] = {0, 0, 0};
	SInt32 height[kFrameModes] = {0, 0, 0};
};

inline bool SameChoice(const FrameChoice& a, const FrameChoice& b) {
	bool same = a.mode == b.mode;
	for (UInt32 i = 0; i < kFrameModes; ++i) {
		same = same && a.width[i] == b.width[i] && a.height[i] == b.height[i];
	}
	return same;
}

// Where the choice lies in an options block.
struct FrameChoiceLayout {
	UInt32 mode = 0;    // SInt32
	UInt32 width = 0;   // SInt32[3], by mode
	UInt32 height = 0;  // SInt32[3], by mode
};

inline SInt32& OptionAt(UInt8* block, UInt32 offset) { return *reinterpret_cast<SInt32*>(block + offset); }

inline FrameChoice ReadChoice(const UInt8* block, const FrameChoiceLayout& layout) {
	UInt8* bytes = const_cast<UInt8*>(block);
	FrameChoice choice;
	choice.mode = OptionAt(bytes, layout.mode);
	for (UInt32 i = 0; i < kFrameModes; ++i) {
		choice.width[i] = OptionAt(bytes, layout.width + 4 * i);
		choice.height[i] = OptionAt(bytes, layout.height + 4 * i);
	}
	return choice;
}

inline void WriteChoice(UInt8* block, const FrameChoiceLayout& layout, const FrameChoice& choice) {
	OptionAt(block, layout.mode) = choice.mode;
	for (UInt32 i = 0; i < kFrameModes; ++i) {
		OptionAt(block, layout.width + 4 * i) = choice.width[i];
		OptionAt(block, layout.height + 4 * i) = choice.height[i];
	}
}

// A VR session's hold on the frame choice.
class FrameSession {
public:
	// A block about to be applied. Returns what is applied in its place:
	// the headset's frame in a window, the other modes' sizes as they come.
	// Without a frame (a headset that recommends none) the block stays as
	// it is and nothing is remembered.
	FrameChoice OnApply(const FrameChoice& incoming, const FrameSize& frame, SInt32 windowedMode) {
		if (frame.width == 0 || frame.height == 0 || windowedMode < 0 ||
		    static_cast<UInt32>(windowedMode) >= kFrameModes) {
			return incoming;
		}
		if (!m_known) {
			m_known = true;
			m_players = incoming;
		}
		FrameChoice applied = incoming;
		applied.mode = windowedMode;
		applied.width[windowedMode] = static_cast<SInt32>(frame.width);
		applied.height[windowedMode] = static_cast<SInt32>(frame.height);
		return applied;
	}

	// A block about to be written to disk: the player's own choice once the
	// session has taken one over, the block's otherwise.
	FrameChoice OnSave(const FrameChoice& outgoing) const { return m_known ? m_players : outgoing; }

	bool Known() const { return m_known; }
	const FrameChoice& Players() const { return m_players; }

private:
	bool m_known = false;
	FrameChoice m_players;
};

}  // namespace blvr::vr
