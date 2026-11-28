#pragma once

#include "core/Types.h"

namespace blvr::render {

// The monitor's copy of what the headset shows.
//
// The headset paces the game: a tick waits for the compositor's beat. One
// picture a tick also goes to the game's window, with no wait for the
// monitor asked. Something else may still hold that present: a frame limiter
// another plugin has put into it - MEASURED: the Fusion Fix's, 60 a second
// by default, held every tick of a 75 Hz headset to 16.7 ms (run
// win-fusionfix-hub of 19:36) - or a monitor sync forced in the graphics
// driver. The headset then gets the limiter's rate.
//
// So the present's time is watched. A present that shows a picture without
// waiting returns in well under a millisecond; where three in a row held the
// game longer than kPresentHeldMs, the monitor gets every second tick's
// picture from then on, and again every fourth and eighth if that is still
// too many. The limiter is then never reached before its own time is up, and
// holds nothing. It stays that way for the session: trying more again would
// hold the headset each time it is tried.
//
// Pure; tests/MirrorPaceTest.cpp.

constexpr float kPresentHeldMs = 3.0f;
constexpr UInt32 kHeldInARow = 3;
constexpr UInt32 kMirrorSparsest = 8;

struct MirrorPace {
	UInt32 every = 1;  // the monitor gets every n-th tick's picture
	UInt32 since = 0;  // ticks since it last got one
	UInt32 held = 0;   // presents in a row that held the game
};

// Once a tick: whether this tick's picture goes to the monitor.
inline bool MirrorShows(MirrorPace& pace) {
	if (++pace.since < pace.every) {
		return false;
	}
	pace.since = 0;
	return true;
}

// After a picture went to the monitor: how long that held the game. True when
// the monitor gets fewer pictures from now on.
inline bool MirrorTook(MirrorPace& pace, float milliseconds) {
	if (!(milliseconds > kPresentHeldMs)) {
		pace.held = 0;
		return false;
	}
	if (++pace.held < kHeldInARow || pace.every >= kMirrorSparsest) {
		return false;
	}
	pace.held = 0;
	pace.every *= 2;
	return true;
}

}  // namespace blvr::render
