#pragma once

#include <cstdlib>

#include "core/Types.h"

namespace blvr::mock {

// The stand-in gamepad's script: what the pad's sticks, triggers and buttons
// are at which time. One line a key,
//   <seconds> <left x> <left y> <right x> <right y> [buttons] [left trigger] [right trigger]
// the sticks from -1 to 1 (x: right is positive; y: up is positive, as XInput
// has it), the triggers from 0 to 1, the buttons XInput's bit mask in
// hexadecimal (0x1000 A, 0x2000 B, 0x4000 X, 0x8000 Y, 0x0100 / 0x0200 the
// shoulders, 0x0040 / 0x0080 the sticks pressed, 0x0010 Start, 0x0020 Back,
// 0x0001..0x0008 the pad up, down, left, right). A key holds from its time
// until the next key's; before the first the pad is at rest. '#' starts a
// comment. The seconds count from the game's start.
//
// Pure; tests/PadScriptTest.cpp. tools/mock-xinput/MockXInput.cpp serves it
// to the game as XInput's pad 0.

constexpr UInt32 kPadKeys = 64;

struct PadKey {
	float seconds = 0.0f;
	float leftX = 0.0f, leftY = 0.0f, rightX = 0.0f, rightY = 0.0f;
	float leftTrigger = 0.0f, rightTrigger = 0.0f;
	UInt32 buttons = 0;
};

struct PadScript {
	PadKey keys[kPadKeys];
	UInt32 count = 0;
	UInt32 malformed = 0;  // lines that were neither a key nor a comment
	UInt32 dropped = 0;    // keys there was no room for
};

// Reads one line into a key. False for a blank line, a comment, or a line
// that is not a key; *malformed says whether it was the last.
inline bool ParsePadLine(const char* line, PadKey& key, bool* malformed) {
	*malformed = false;
	while (*line == ' ' || *line == '\t') ++line;
	if (*line == 0 || *line == '#' || *line == '\r' || *line == '\n') {
		return false;
	}
	PadKey read;
	float* numbers[5] = {&read.seconds, &read.leftX, &read.leftY, &read.rightX, &read.rightY};
	const char* at = line;
	char* end = nullptr;
	for (float* number : numbers) {
		const double value = std::strtod(at, &end);
		if (end == at) {
			*malformed = true;
			return false;
		}
		*number = static_cast<float>(value);
		at = end;
	}
	// The rest is optional, in order: buttons, left trigger, right trigger.
	const unsigned long buttons = std::strtoul(at, &end, 16);
	if (end != at) {
		read.buttons = static_cast<UInt32>(buttons);
		at = end;
		float* triggers[2] = {&read.leftTrigger, &read.rightTrigger};
		for (float* trigger : triggers) {
			const double value = std::strtod(at, &end);
			if (end == at) {
				break;
			}
			*trigger = static_cast<float>(value);
			at = end;
		}
	}
	while (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n') ++at;
	if ((*at != 0 && *at != '#') || read.seconds < 0.0f) {
		*malformed = true;
		return false;
	}
	key = read;
	return true;
}

// Parses a whole script; the keys end up in the order of their times.
inline PadScript ParsePadScript(const char* text) {
	PadScript script;
	if (text == nullptr) {
		return script;
	}
	char line[256];
	const char* at = text;
	while (*at != 0) {
		UInt32 length = 0;
		while (*at != 0 && *at != '\n') {
			if (length + 1 < sizeof(line)) {
				line[length++] = *at;
			}
			++at;
		}
		if (*at == '\n') ++at;
		line[length] = 0;
		PadKey key;
		bool malformed = false;
		if (!ParsePadLine(line, key, &malformed)) {
			script.malformed += malformed ? 1 : 0;
			continue;
		}
		if (script.count == kPadKeys) {
			++script.dropped;
			continue;
		}
		UInt32 place = script.count++;
		for (; place > 0 && script.keys[place - 1].seconds > key.seconds; --place) {
			script.keys[place] = script.keys[place - 1];
		}
		script.keys[place] = key;
	}
	return script;
}

// The pad at a time: the last key at or before it, or a pad at rest.
inline PadKey PadKeyAt(const PadScript& script, float seconds) {
	PadKey now;
	for (UInt32 i = 0; i < script.count && script.keys[i].seconds <= seconds; ++i) {
		now = script.keys[i];
	}
	return now;
}

// The pad as XInput reports it (XINPUT_GAMEPAD's fields).
struct PadReport {
	UInt16 buttons = 0;
	UInt8 leftTrigger = 0, rightTrigger = 0;
	SInt16 leftX = 0, leftY = 0, rightX = 0, rightY = 0;
};

inline SInt16 StickUnits(float value) {
	const float clamped = value < -1.0f ? -1.0f : (value > 1.0f ? 1.0f : value);
	const float units = clamped * 32767.0f;
	return static_cast<SInt16>(units >= 0.0f ? units + 0.5f : units - 0.5f);
}

inline UInt8 TriggerUnits(float value) {
	const float clamped = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
	return static_cast<UInt8>(clamped * 255.0f + 0.5f);
}

inline PadReport ToReport(const PadKey& key) {
	PadReport report;
	report.buttons = static_cast<UInt16>(key.buttons & 0xFFFFu);
	report.leftTrigger = TriggerUnits(key.leftTrigger);
	report.rightTrigger = TriggerUnits(key.rightTrigger);
	report.leftX = StickUnits(key.leftX);
	report.leftY = StickUnits(key.leftY);
	report.rightX = StickUnits(key.rightX);
	report.rightY = StickUnits(key.rightY);
	return report;
}

inline bool SameReport(const PadReport& a, const PadReport& b) {
	return a.buttons == b.buttons && a.leftTrigger == b.leftTrigger && a.rightTrigger == b.rightTrigger &&
	       a.leftX == b.leftX && a.leftY == b.leftY && a.rightX == b.rightX && a.rightY == b.rightY;
}

}  // namespace blvr::mock
