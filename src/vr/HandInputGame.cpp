#include "vr/HandInputGame.h"

#include <cmath>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "game/EngineLayout.h"
#include "vr/GazeHooks.h"
#include "vr/HandInput.h"
#include "vr/Runtime.h"

namespace blvr::vr {

namespace {

using game::Field;
using game::Vector;

// thiscall on the viewport, ret 10h (game/Sites.h, JoyAxis).
using JoyAxisFn = void(__thiscall*)(void* viewport, void* input, int key, float value, float seconds);
JoyAxisFn g_joyAxis = nullptr;

HandKeys g_keys;
TurnLedger g_turn;
PadWish g_last;
DWORD g_lastTick = 0;

// The log's account: every key the first few dozen times, every walk and
// every turn - enough for a run to show what reached the game.
constexpr UInt32 kKeysSaid = 60;
UInt32 g_keysSaid = 0;
bool g_walking = false;
Vector g_walkFrom{};
DWORD g_walkBegan = 0;

void SayKeys(const KeyChange* changes, UInt32 count) {
	for (UInt32 i = 0; i < count && g_keysSaid < kKeysSaid; ++i, ++g_keysSaid) {
		BLVR_LOG("Hands: the pad's key %02Xh %s", changes[i].key, changes[i].down ? "goes down" : "comes up");
	}
}

// Where a walk began and how far the figure came by its end.
void SayWalk(const PadWish& wish, void* figure) {
	const bool walking = wish.strafe != 0.0f || wish.forward != 0.0f;
	if (walking == g_walking) {
		return;
	}
	g_walking = walking;
	const Vector place = figure != nullptr ? Field<Vector>(figure, game::kActorLocation) : Vector{};
	if (walking) {
		g_walkFrom = place;
		g_walkBegan = GetTickCount();
		BLVR_LOG("Hands: the stick is pushed - to the game's left stick %.2f to the right, %.2f forward", wish.strafe, wish.forward);
		return;
	}
	// The way it went as the engine's yaw has it: 0 along x, a quarter turn
	// (16384) along y.
	const float dx = place.x - g_walkFrom.x, dy = place.y - g_walkFrom.y;
	const int heading = static_cast<int>(std::lround(std::atan2(dy, dx) * (65536.0f / 6.28318531f))) & 0xFFFF;
	BLVR_LOG("Hands: the stick is let go after %.1f s - the figure%s came %.0f of the engine's units over the ground, heading %d",
	         (GetTickCount() - g_walkBegan) / 1000.0f, figure != nullptr ? "" : " (not known here)", std::sqrt(dx * dx + dy * dy),
	         heading);
}

// The left stick's axes, as the game's input update hands a pad's on: every
// tick while pushed, and its rest once.
void GiveStick(void* viewport, const PadWish& wish, float seconds) {
	void* input = Field<void*>(viewport, game::kViewportInput);
	if (g_joyAxis == nullptr || input == nullptr) {
		return;
	}
	if (AxisGoes(wish.strafe, g_last.strafe)) {
		g_joyAxis(viewport, input, static_cast<int>(pad::kLeftStickX), wish.strafe, seconds);
	}
	if (AxisGoes(wish.forward, g_last.forward)) {
		g_joyAxis(viewport, input, static_cast<int>(pad::kLeftStickY), wish.forward, seconds);
	}
}

}  // namespace

void InstallHandInput(const game::SiteTable& sites) {
	g_joyAxis = reinterpret_cast<JoyAxisFn>(sites.Get(game::Site::JoyAxis));
	if (g_joyAxis == nullptr) {
		BLVR_LOG("Hands: the game's stick input is not found - the runtime's stick will not walk the figure");
	}
}

SInt32 HandInputAtTickStart(void* viewport, float headRight, void* figure) {
	chasm::LinkHands hands;
	float turnTotal = 0.0f;
	const bool given = RuntimeHands(hands, turnTotal);
	static bool s_given = false;
	if (given != s_given) {
		s_given = given;
		BLVR_LOG(given ? "Hands: the runtime says what the player's hands ask for - it goes to the game as a gamepad's input"
		               : "Hands: the runtime gives no hands - nothing of them reaches the game");
	}
	const DWORD now = GetTickCount();
	const float seconds = g_lastTick != 0 ? static_cast<float>(now - g_lastTick) / 1000.0f : 0.0f;
	g_lastTick = now;
	const PadWish wish = g_keys.Update(given ? &hands : nullptr, headRight, now);
	KeyChange changes[pad::kCount];
	const UInt32 count = KeyChanges(g_last.down, wish.down, changes);
	for (UInt32 i = 0; i < count; ++i) {
		GiveKey(viewport, changes[i].key, changes[i].down);
	}
	SayKeys(changes, count);
	GiveStick(viewport, wish, seconds > 0.1f ? 0.1f : seconds);
	SayWalk(wish, figure);
	g_last = wish;
	if (!given) {
		g_turn.Forget();
		return 0;
	}
	const SInt32 turn = g_turn.Step(turnTotal);
	NoteTurnApplied(g_turn.Applied());
	return turn;
}

}  // namespace blvr::vr
