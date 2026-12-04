#pragma once

#include "core/Types.h"
#include "vr/ChasmLink.h"
#include "vr/EyeProjection.h"

namespace blvr::vr {

// The runtime's laser on the menu's panel as the game's mouse in its menus.
// Pure decisions; the caller is vr/HandInputGame.cpp.
//
// The framework's runtime says where its laser meets the panel of the game's
// menu (LinkHands::cursorUv, the HUD texture's own 0..1 from its upper left)
// and whether its trigger is pulled (kHandsCursorDown) - READ: its
// mechanics.rs, menu_controls; a pull on the panel is no "accept" press. In a
// menu the HUD texture is the menu's part of the frame, copied unscaled
// (vr/RuntimeChasm.cpp, NoteInterface; `part`, in the frame's pixels).
//
// The game's menu cursor is absolute: two floats on the viewport, in pixels,
// which its window procedure fills from the system's cursor (READ:
// 0x01AF55C0, WM_MOUSEMOVE; the Fusion Fix's IsMenuCursor). The button is the
// key 01h, pressed and released through CauseInputEvent as the window
// procedure does for WM_LBUTTONDOWN / UP (READ; MEASURED: a posted click
// reaches the game as 01h, run win-shot).

constexpr UInt32 kMouseLeft = 0x01;

struct PointerWish {
	bool place = false;     // put the cursor at (x, y), the frame's pixels
	float x = 0.0f, y = 0.0f;
	int click = 0;          // 1: the button goes down, -1: it comes up
};

class MenuPointer {
public:
	// `hands`: null while the runtime gives none. `part`: the menu's part of
	// the frame (empty: no menu picture handed over).
	PointerWish Update(const chasm::LinkHands* hands, const PixelRect& part) {
		PointerWish wish;
		const UInt32 onPanel = chasm::kHandsMenuMode | chasm::kHandsCursor;
		const bool on = hands != nullptr && (hands->flags & onPanel) == onPanel && part.width != 0 && part.height != 0;
		if (on) {
			wish.place = true;
			wish.x = static_cast<float>(part.x) + Unit(hands->cursorUv[0]) * static_cast<float>(part.width);
			wish.y = static_cast<float>(part.y) + Unit(hands->cursorUv[1]) * static_cast<float>(part.height);
		}
		// The button is down only while the laser is on the panel and pulled:
		// off it, or with the hands or the menu gone, it comes up.
		const bool down = on && (hands->flags & chasm::kHandsCursorDown) != 0;
		if (down != down_) {
			wish.click = down ? 1 : -1;
			down_ = down;
		}
		return wish;
	}
	bool Down() const { return down_; }
	// Whether a key event of the game's own is kept from it: its release of
	// the button while the laser's trigger holds it (the input update lets go
	// of a key the system says is up - READ: 0x01AF2880, the loop at its end).
	bool KeepsDown(UInt32 key, int action, int releaseAction) const {
		return down_ && key == kMouseLeft && action == releaseAction;
	}

private:
	static float Unit(float value) { return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value); }

	bool down_ = false;
};

}  // namespace blvr::vr
