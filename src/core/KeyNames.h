#pragma once

#include "core/Types.h"

namespace blvr {

// A key of the settings file as the number the game knows it by - Windows'
// virtual-key code for the keyboard: a letter or a digit ("R", "5"), a
// function key ("F9"), a name ("Home", "Insert", ...), a gamepad's button
// ("PadA", "PadL3", ...), or the code itself in hexadecimal ("0x78"). 0 for a
// text that is none of these - and for "None", which switches a key off.
// Case does not matter.
//
// A gamepad's buttons reach the game as key events with numbers of their own
// (MEASURED: the harness's stand-in pad pressing each in turn, run
// win-pad-buttons; they are Unreal Engine 2's IK_Joy1 .. IK_Joy16).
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
		{"pada", 0xC8},      {"padb", 0xC9},     {"padx", 0xCA},    {"pady", 0xCB},     {"padlb", 0xCC},
		{"padrb", 0xCD},     {"padback", 0xCE},  {"padstart", 0xCF}, {"padl3", 0xD0},   {"padr3", 0xD1},
		{"padrt", 0xD2},     {"padlt", 0xD3},    {"padup", 0xD4},   {"padright", 0xD5}, {"paddown", 0xD6},
		{"padleft", 0xD7},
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

// Two keys pressed together - a gamepad's way to a function of the plugin
// that has no button of its own ("PadL3+PadR3"). Fed the game's key events:
// the press that completes the pair is the chord, in either order. OnEvent
// says whether the event is to be kept from the game: the completing press
// and all of that key until it is up again - the game then sees the first key
// alone, not both.
//
// The game does not say when a key it never saw go down comes up: it presses
// such a key anew at every input update while the button is held, and sends
// no release (MEASURED: run win-pad-recenter of 2026-11-28, a press every
// tick and none after the button was let go). So the key is up when an input
// update brought no press of it: OnTick, called once before each update.
struct KeyChord {
	UInt32 first = 0;
	UInt32 second = 0;
	bool firstDown = false;
	bool secondDown = false;
	bool pressed = false;      // the chord, not yet taken
	UInt32 swallowed = 0;      // the key whose press was kept from the game
	bool seen = false;         // that key was heard of since the last OnTick

	void OnTick() {
		if (swallowed == 0) {
			return;
		}
		if (!seen) {
			(swallowed == first ? firstDown : secondDown) = false;
			swallowed = 0;
		}
		seen = false;
	}

	bool OnEvent(int key, int action, int pressAction, int releaseAction) {
		if (first == 0 || second == 0 || (key != static_cast<int>(first) && key != static_cast<int>(second))) {
			return false;
		}
		bool& down = key == static_cast<int>(first) ? firstDown : secondDown;
		const bool otherDown = key == static_cast<int>(first) ? secondDown : firstDown;
		if (swallowed == static_cast<UInt32>(key)) {
			// The game never saw this key go down: it sees nothing of it
			// until it is up again.
			seen = true;
			if (action == releaseAction) {
				down = false;
				swallowed = 0;
			}
			return true;
		}
		if (action == pressAction) {
			const bool completes = !down && otherDown;
			down = true;
			if (completes) {
				pressed = true;
				swallowed = static_cast<UInt32>(key);
				seen = true;
				return true;
			}
			return false;
		}
		if (action == releaseAction) {
			down = false;
		}
		return false;
	}
	bool Take() {
		const bool was = pressed;
		pressed = false;
		return was;
	}
};

// "PadL3+PadR3" as a chord: two different keys by name, a plus between,
// spaces allowed. Anything else leaves the chord without keys; false says the
// text was meant as a chord and is none (nothing, or "None", is meant as none).
inline bool ParseChord(const char* text, KeyChord& chord) {
	chord = KeyChord{};
	if (text == nullptr) {
		return true;
	}
	char names[2][16] = {};
	UInt32 lengths[2] = {0, 0};
	UInt32 part = 0;
	for (; *text != '\0'; ++text) {
		if (*text == ' ' || *text == '\t') {
			continue;
		}
		if (*text == '+') {
			if (++part > 1) {
				return false;
			}
			continue;
		}
		if (lengths[part] + 1 >= sizeof(names[part])) {
			return false;
		}
		names[part][lengths[part]++] = *text;
	}
	const char* n = names[0];
	const auto is = [](char c, char letter) { return c == letter || c == letter - 'a' + 'A'; };
	if (part == 0 && (lengths[0] == 0 || (lengths[0] == 4 && is(n[0], 'n') && is(n[1], 'o') && is(n[2], 'n') && is(n[3], 'e')))) {
		return true;
	}
	const UInt32 a = part == 1 ? KeyByName(names[0]) : 0;
	const UInt32 b = part == 1 ? KeyByName(names[1]) : 0;
	if (a == 0 || b == 0 || a == b) {
		return false;
	}
	chord.first = a;
	chord.second = b;
	return true;
}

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

// Keys tapped for a test ([Debug] TapKeys): "60:0x1B,63:0x1B" - each key
// pressed at its second since the start and let go at the next tick, in
// time order. For a harness that cannot press keys itself (the Linux one):
// a menu opened and closed by the game's own input, as KeyHold gives it.
constexpr UInt32 kKeyTaps = 8;

struct KeyTap {
	UInt32 atMs = 0;
	UInt32 key = 0;
};

// One entry, "<seconds>:<key>" between begin and end, spaces around the
// parts allowed; seconds may have a fraction (milliseconds kept).
inline bool ParseKeyTap(const char* begin, const char* end, KeyTap& tap) {
	const auto skipSpaces = [](const char*& from, const char* to) {
		while (from < to && *from == ' ') {
			++from;
		}
	};
	skipSpaces(begin, end);
	UInt32 seconds = 0, digits = 0, fraction = 0, scale = 100;
	for (; begin < end && *begin >= '0' && *begin <= '9' && digits < 7; ++begin, ++digits) {
		seconds = seconds * 10 + static_cast<UInt32>(*begin - '0');
	}
	if (digits == 0) {
		return false;
	}
	if (begin < end && *begin == '.') {
		for (++begin; begin < end && *begin >= '0' && *begin <= '9'; ++begin, scale /= 10) {
			fraction += static_cast<UInt32>(*begin - '0') * scale;
		}
	}
	skipSpaces(begin, end);
	if (begin >= end || *begin != ':') {
		return false;
	}
	++begin;
	skipSpaces(begin, end);
	while (end > begin && end[-1] == ' ') {
		--end;
	}
	char name[16] = {};
	if (end - begin <= 0 || end - begin >= static_cast<int>(sizeof(name))) {
		return false;
	}
	for (int i = 0; begin + i < end; ++i) {
		name[i] = begin[i];
	}
	tap.atMs = seconds * 1000 + fraction;
	tap.key = KeyByName(name);
	return tap.key != 0;
}

// Reads the setting into `out` in time order and returns how many; an entry
// that is not "<seconds>:<key>" (KeyByName) is left out and counted in
// *skipped, and so is one past `capacity`.
inline UInt32 ParseKeyTaps(const char* text, KeyTap* out, UInt32 capacity, UInt32* skipped) {
	*skipped = 0;
	if (text == nullptr || text[0] == '\0') {
		return 0;
	}
	UInt32 count = 0;
	for (const char* entry = text;;) {
		const char* end = entry;
		while (*end != '\0' && *end != ',') {
			++end;
		}
		KeyTap tap;
		if (ParseKeyTap(entry, end, tap) && count < capacity) {
			UInt32 at = count++;
			for (; at > 0 && out[at - 1].atMs > tap.atMs; --at) {
				out[at] = out[at - 1];
			}
			out[at] = tap;
		} else {
			++*skipped;
		}
		if (*end == '\0') {
			break;
		}
		entry = end + 1;
	}
	return count;
}

struct KeyTaps {
	KeyTap taps[kKeyTaps];
	UInt32 count = 0;
	UInt32 next = 0;
	bool down = false;

	// What to send the game at a tick's start, one key event a tick: the due
	// tap's press, and its release at the tick after. `key` says which.
	KeyHold::Step OnTick(UInt32 nowMs, UInt32& key) {
		if (down) {
			down = false;
			key = taps[next++].key;
			return KeyHold::Step::Release;
		}
		if (next < count && nowMs >= taps[next].atMs) {
			down = true;
			key = taps[next].key;
			return KeyHold::Step::Press;
		}
		return KeyHold::Step::None;
	}
};

}  // namespace blvr
