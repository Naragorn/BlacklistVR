#pragma once

#include "core/Types.h"

namespace blvr {

// A key of the settings file as a Windows virtual-key code: a letter or a
// digit ("R", "5"), a function key ("F9"), a name ("Home", "Insert", ...), or
// the code itself in hexadecimal ("0x78"). 0 for a text that is none of
// these - and for "None", which switches a key off. Case does not matter.
//
// Pure; tests/KeyNamesTest.cpp.
inline UInt32 KeyByName(const char* text) {
	if (text == nullptr || text[0] == '\0') {
		return 0;
	}
	const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
	const auto same = [&lower](const char* a, const char* b) {
		for (; *a != '\0' && *b != '\0'; ++a, ++b) {
			if (lower(*a) != lower(*b)) {
				return false;
			}
		}
		return *a == *b;
	};
	UInt32 length = 0;
	while (text[length] != '\0') {
		++length;
	}
	if (length > 2 && text[0] == '0' && lower(text[1]) == 'x') {
		UInt32 value = 0;
		for (UInt32 i = 2; i < length; ++i) {
			const char c = lower(text[i]);
			const int digit = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1);
			if (digit < 0 || value > 0xF) {
				return 0;  // not hexadecimal, or more than a byte
			}
			value = value * 16 + static_cast<UInt32>(digit);
		}
		return value;
	}
	if (length == 1) {
		const char c = lower(text[0]);
		if (c >= 'a' && c <= 'z') {
			return static_cast<UInt32>(c - 'a' + 'A');  // VK_A .. VK_Z are the capital letters
		}
		if (c >= '0' && c <= '9') {
			return static_cast<UInt32>(c);
		}
		return 0;
	}
	if (lower(text[0]) == 'f' && length <= 3) {
		UInt32 number = 0;
		bool digits = true;
		for (UInt32 i = 1; i < length; ++i) {
			digits = digits && text[i] >= '0' && text[i] <= '9';
			number = number * 10 + static_cast<UInt32>(text[i] - '0');
		}
		if (digits && number >= 1 && number <= 24) {
			return 0x70 + number - 1;  // VK_F1 is 0x70
		}
	}
	struct Named {
		const char* name;
		UInt32 code;
	};
	static const Named kNames[] = {
		{"backspace", 0x08}, {"tab", 0x09},  {"enter", 0x0D},  {"pause", 0x13},    {"space", 0x20},
		{"pageup", 0x21},    {"pagedown", 0x22}, {"end", 0x23}, {"home", 0x24},     {"left", 0x25},
		{"up", 0x26},        {"right", 0x27}, {"down", 0x28},   {"insert", 0x2D},   {"delete", 0x2E},
		{"scrolllock", 0x91},
	};
	for (const Named& named : kNames) {
		if (same(text, named.name)) {
			return named.code;
		}
	}
	return 0;
}

// A key of the plugin's own, taken from the key events the game itself gets
// (its viewport's CauseInputEvent; the game's key numbers are Windows' for
// the keyboard - measured for Enter and F9, run win-keys): a press of the
// wanted key is kept until the frame asks for it, once. A key the game does
// not get - another program is in front - is thereby not the plugin's
// either, and a test can press it the way it presses the game's keys.
struct KeyLatch {
	bool pressed = false;
	void OnEvent(UInt32 wanted, int key, int action, int pressAction) {
		if (wanted != 0 && action == pressAction && key == static_cast<int>(wanted)) {
			pressed = true;
		}
	}
	bool Take() {
		const bool was = pressed;
		pressed = false;
		return was;
	}
};

// A key held down for a test ([Debug] HoldKey): the game lets go of a key
// whose press only came as an event - its input update finds the keyboard
// not holding it (docs/engine.md). So the press is given once, the game's
// own release of that key is swallowed while the hold lasts, and the release
// is given when it is over. Times are milliseconds on the caller's clock.
struct KeyHold {
	UInt32 key = 0;
	UInt32 fromMs = 0;
	UInt32 untilMs = 0;
	bool down = false;
	bool over = false;

	enum class Step { None, Press, Release };

	// What to send the game at a tick's start.
	Step OnTick(UInt32 nowMs) {
		if (key == 0 || over) {
			return Step::None;
		}
		if (!down) {
			if (nowMs >= untilMs) {
				over = true;
				return Step::None;
			}
			if (nowMs >= fromMs) {
				down = true;
				return Step::Press;
			}
			return Step::None;
		}
		if (nowMs >= untilMs) {
			down = false;
			over = true;
			return Step::Release;
		}
		return Step::None;
	}

	// Whether a key event on its way into the game is the game's own release
	// of the held key.
	bool Swallows(int eventKey, int action, int releaseAction) const {
		return down && key != 0 && eventKey == static_cast<int>(key) && action == releaseAction;
	}
};

}  // namespace blvr
