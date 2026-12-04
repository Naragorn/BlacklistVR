// What the player's hands ask for, as the game's pad (vr/HandInput.h).

#include <cmath>
#include <cstdio>

#include "vr/HandInput.h"

using namespace blvr;
using namespace blvr::vr;
using blvr::vr::chasm::LinkHands;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

UInt32 Bit(UInt32 key) { return 1u << (key - pad::kFirst); }

UInt64 Held(int action) { return 1ull << action; }

void Bindings() {
	std::printf("Which of the game's keys an action is\n");
	Check(KeyOf(act::kFire) == pad::kRightTrigger && KeyOf(act::kAimDownSights) == pad::kLeftTrigger, "fire and aim: the triggers");
	Check(KeyOf(act::kJump) == pad::kA && KeyOf(act::kSprint) == pad::kA && KeyOf(act::kUse) == pad::kA,
	      "jump, sprint and use: A, as the game has them on one button");
	Check(KeyOf(act::kCrouch) == pad::kLeftStick && KeyOf(act::kReload) == pad::kRightStick, "crouch and reload: the sticks pressed");
	Check(KeyOf(act::kMelee) == pad::kX && KeyOf(act::kThrow) == pad::kLeftShoulder, "hand to hand: X; a gadget: the left shoulder");
	Check(KeyOf(act::kNextWeapon) == pad::kDown && KeyOf(act::kPrevWeapon) == pad::kRight && KeyOf(act::kFlashlight) == pad::kUp,
	      "the other weapon, the pistol, the goggles: the directional pad");
	Check(KeyOf(act::kMenu) == pad::kStart && KeyOf(act::kMenuAccept) == pad::kA && KeyOf(act::kMenuBack) == pad::kB,
	      "the menu, yes and back");
	Check(KeyOf(act::kMenuUp) == pad::kUp && KeyOf(act::kMenuDown) == pad::kDown && KeyOf(act::kMenuLeft) == pad::kLeft &&
	          KeyOf(act::kMenuRight) == pad::kRight,
	      "through a menu: the directional pad");
	Check(KeyOf(act::kGestureHeadTop) == pad::kB && !IsHeld(act::kGestureHeadTop), "cover: a hand's grip on top of the head presses B");
	Check(KeyOf(act::kGestureChest) == 0, "the chest's grip: nothing (the off hand's never comes, the gun hand's is the gun's)");
	Check(KeyOf(act::kUseHold) == 0 && KeyOf(16) == 0 && KeyOf(63) == 0 && KeyOf(-1) == 0 && KeyOf(64) == 0,
	      "an action the game has no key for, and a number that is none: no key");
	Check(IsHeld(act::kFire) && IsHeld(act::kAimDownSights) && IsHeld(act::kJump) && IsHeld(act::kSprint) && IsHeld(act::kMenuUp),
	      "what is held as long as the hand holds it");
	Check(!IsHeld(act::kUse) && !IsHeld(act::kCrouch) && !IsHeld(act::kReload) && !IsHeld(act::kMenu) && !IsHeld(act::kMenuAccept),
	      "what is a press");
}

void Keys() {
	std::printf("The pad's keys of a tick\n");
	HandKeys keys;
	LinkHands hands;
	hands.presses[act::kReload] = 7;  // pressed before the plugin listened
	PadWish wish = keys.Update(&hands, 0.0f, 1000);
	Check(wish.down == 0, "the first hands seen: presses of before are not played");
	wish = keys.Update(&hands, 0.0f, 1010);
	Check(wish.down == 0, "nothing new: nothing down");

	hands.presses[act::kReload] = 8;
	wish = keys.Update(&hands, 0.0f, 1020);
	Check(wish.down == Bit(pad::kRightStick), "a press: its key goes down");
	wish = keys.Update(&hands, 0.0f, 1020 + kPulseMs - 1);
	Check(wish.down == Bit(pad::kRightStick), "and stays down for the pulse's length");
	wish = keys.Update(&hands, 0.0f, 1020 + kPulseMs);
	Check(wish.down == 0, "then it comes up");

	hands.presses[act::kReload] = 10;
	wish = keys.Update(&hands, 0.0f, 2000);
	Check(wish.down == Bit(pad::kRightStick), "two presses between two ticks: one pulse");
	hands.presses[act::kCrouch] = 65535;
	keys.Update(&hands, 0.0f, 3000);
	hands.presses[act::kCrouch] = 0;
	wish = keys.Update(&hands, 0.0f, 3200);
	Check(wish.down == Bit(pad::kLeftStick), "the count wrapped: a press all the same");

	hands.held = Held(act::kFire) | Held(act::kJump);
	wish = keys.Update(&hands, 0.0f, 4000);
	Check(wish.down == (Bit(pad::kRightTrigger) | Bit(pad::kA)), "held: down");
	hands.held = Held(act::kFire);
	wish = keys.Update(&hands, 0.0f, 4010);
	Check(wish.down == Bit(pad::kRightTrigger), "let go: up, the other stays");
	hands.held = Held(act::kReload) | Held(act::kMenu) | Held(act::kUseHold);
	wish = keys.Update(&hands, 0.0f, 4020);
	Check(wish.down == 0, "a press's action held, and one without a key: nothing");

	hands.held = Held(act::kSprint);
	hands.presses[act::kUse] = 1;
	wish = keys.Update(&hands, 0.0f, 5000);
	Check(wish.down == Bit(pad::kA), "a held action and a press on one key: down once");
	wish = keys.Update(&hands, 0.0f, 5000 + kPulseMs);
	Check(wish.down == Bit(pad::kA), "the pulse over, the hold goes on");
	hands.held = 0;
	wish = keys.Update(&hands, 0.0f, 5300);
	Check(wish.down == 0, "both over: up");

	std::printf("The aim's key over a gap\n");
	Check(ReleaseDelayMs(act::kAimDownSights) == kAimReleaseMs && ReleaseDelayMs(act::kFire) == 0 && ReleaseDelayMs(act::kJump) == 0 &&
	          ReleaseDelayMs(-1) == 0,
	      "only the aim's key waits before it comes up");
	hands.held = Held(act::kAimDownSights);
	wish = keys.Update(&hands, 0.0f, 6000);
	Check(wish.down == Bit(pad::kLeftTrigger), "the sight at the eye: the left trigger");
	hands.held = 0;
	wish = keys.Update(&hands, 0.0f, 6030);
	Check(wish.down == Bit(pad::kLeftTrigger), "the sight off the eye for a moment - a shot's kick: still down");
	hands.held = Held(act::kAimDownSights);
	wish = keys.Update(&hands, 0.0f, 6080);
	hands.held = 0;
	wish = keys.Update(&hands, 0.0f, 6080 + kAimReleaseMs - 1);
	Check(wish.down == Bit(pad::kLeftTrigger), "back and off again: the wait counts from when it was last there");
	wish = keys.Update(&hands, 0.0f, 6080 + kAimReleaseMs);
	Check(wish.down == 0, "off for the whole wait: up");
	wish = keys.Update(&hands, 0.0f, 6080 + 3 * kAimReleaseMs);
	Check(wish.down == 0, "and stays up");
	hands.held = Held(act::kAimDownSights);
	keys.Update(&hands, 0.0f, 7000);
	wish = keys.Update(nullptr, 0.0f, 7010);
	Check(wish.down == 0, "no hands any more: up at once");
	hands.held = 0;
	wish = keys.Update(&hands, 0.0f, 7020);
	Check(wish.down == 0, "and not down again when the hands are back");

	std::printf("The pad's keys of a tick, on\n");
	hands.presses[act::kMelee] = 1;
	wish = keys.Update(&hands, 0.0f, 0xFFFFFFF0u);
	Check(wish.down == Bit(pad::kX), "a pulse begun just before the clock wraps");
	wish = keys.Update(&hands, 0.0f, 0x00000010u);
	Check(wish.down == Bit(pad::kX), "is still down just after");
	wish = keys.Update(&hands, 0.0f, 0x00000010u + kPulseMs);
	Check(wish.down == 0, "and up when its time is over");

	hands.presses[act::kMelee] = 2;
	wish = keys.Update(&hands, 0.0f, 9000);
	Check(wish.down == Bit(pad::kX), "a press ...");
	wish = keys.Update(nullptr, 0.0f, 9010);
	Check(wish.down == 0 && wish.strafe == 0.0f && wish.forward == 0.0f, "no hands any more: everything up");
	hands.presses[act::kMelee] = 5;
	wish = keys.Update(&hands, 0.0f, 9020);
	Check(wish.down == 0, "hands again: what was pressed meanwhile is not played");
}

void Stick() {
	std::printf("The stick, by the camera\n");
	HandKeys keys;
	LinkHands hands;
	hands.moveXy[0] = 0.0f, hands.moveXy[1] = 1.0f;
	PadWish wish = keys.Update(&hands, 0.0f, 0);
	Check(Near(wish.strafe, 0.0f) && Near(wish.forward, 1.0f), "the head along the camera: forward is forward");
	const float quarter = 1.57079633f;
	wish = keys.Update(&hands, quarter, 0);
	Check(Near(wish.strafe, 1.0f) && Near(wish.forward, 0.0f), "the head a quarter turn to the right: forward is the camera's right");
	wish = keys.Update(&hands, -quarter, 0);
	Check(Near(wish.strafe, -1.0f) && Near(wish.forward, 0.0f), "to the left: the camera's left");
	hands.moveXy[0] = 1.0f, hands.moveXy[1] = 0.0f;
	wish = keys.Update(&hands, quarter, 0);
	Check(Near(wish.strafe, 0.0f) && Near(wish.forward, -1.0f), "the head to the right, the stick to the right: the camera's back");
	hands.moveXy[0] = 0.6f, hands.moveXy[1] = 0.8f;
	wish = keys.Update(&hands, 0.7f, 0);
	Check(Near(wish.strafe * wish.strafe + wish.forward * wish.forward, 1.0f), "the push keeps its strength");
	hands.moveXy[0] = 3.0f, hands.moveXy[1] = -4.0f;
	wish = keys.Update(&hands, 0.0f, 0);
	Check(Near(wish.strafe, 0.6f) && Near(wish.forward, -0.8f), "a push beyond the stick's rim: brought back to it");
	hands.moveXy[0] = 0.0f, hands.moveXy[1] = 1.0f;
	hands.flags = chasm::kHandsMenuMode;
	wish = keys.Update(&hands, 0.0f, 0);
	Check(wish.strafe == 0.0f && wish.forward == 0.0f, "in a menu the stick walks nobody");

	Check(!AxisGoes(0.0f, 0.0f), "an axis at rest that was at rest: not sent, the game's own input stands");
	Check(AxisGoes(0.5f, 0.0f) && AxisGoes(0.5f, 0.5f), "an axis pushed: sent every tick");
	Check(AxisGoes(0.0f, 0.5f), "let go: its rest is sent once");

	std::printf("The game's own release of a key the hands hold\n");
	const UInt32 held = Bit(pad::kLeftTrigger) | Bit(pad::kA);
	Check(KeepsDown(held, static_cast<int>(pad::kLeftTrigger), 5, 5), "a key the hands hold, released by the game: kept down");
	Check(KeepsDown(held, static_cast<int>(pad::kA), 5, 5), "another one of them: kept down");
	Check(!KeepsDown(held, static_cast<int>(pad::kRightTrigger), 5, 5), "a pad key the hands do not hold: the game's release passes");
	Check(!KeepsDown(held, static_cast<int>(pad::kLeftTrigger), 1, 5), "a press of it: passes");
	Check(!KeepsDown(held, static_cast<int>(pad::kLeftTrigger), 2, 5), "its repeat: passes");
	Check(!KeepsDown(0, static_cast<int>(pad::kLeftTrigger), 5, 5), "the hands hold nothing: passes");
	Check(!KeepsDown(0xFFFFFFFFu, static_cast<int>(pad::kFirst) - 1, 5, 5) &&
	          !KeepsDown(0xFFFFFFFFu, static_cast<int>(pad::kFirst + pad::kCount), 5, 5) && !KeepsDown(0xFFFFFFFFu, 0x57, 5, 5) &&
	          !KeepsDown(0xFFFFFFFFu, -1, 5, 5),
	      "a key that is no pad key: passes, whatever the hands hold");
	Check(KeepsDown(0xFFFFFFFFu, static_cast<int>(pad::kFirst), 5, 5) &&
	          KeepsDown(0xFFFFFFFFu, static_cast<int>(pad::kFirst + pad::kCount) - 1, 5, 5),
	      "the first and the last pad key");

	Check(TriggerAxis(Bit(pad::kLeftTrigger), pad::kLeftTrigger) == 1.0f && TriggerAxis(Bit(pad::kLeftTrigger), pad::kRightTrigger) == 0.0f &&
	          TriggerAxis(0, pad::kLeftTrigger) == 0.0f,
	      "a trigger is a key and an axis, as a pad gives both: pulled through while its key is down");
}

void Changes() {
	std::printf("What changes on the pad\n");
	KeyChange changes[pad::kCount];
	Check(KeyChanges(0, 0, changes) == 0, "nothing");
	UInt32 count = KeyChanges(0, Bit(pad::kA) | Bit(pad::kLeft), changes);
	Check(count == 2 && changes[0].key == pad::kA && changes[0].down && changes[1].key == pad::kLeft && changes[1].down,
	      "two keys go down");
	count = KeyChanges(Bit(pad::kA) | Bit(pad::kLeft), Bit(pad::kLeft) | Bit(pad::kRightTrigger), changes);
	Check(count == 2 && changes[0].key == pad::kA && !changes[0].down && changes[1].key == pad::kRightTrigger && changes[1].down,
	      "one comes up, one goes down, one stays");
	Check(KeyChanges(0xFFFF, 0, changes) == pad::kCount, "all sixteen come up");
}

void Turning() {
	std::printf("The turning the runtime asks for\n");
	TurnLedger turn;
	Check(turn.Step(1.0f) == 0, "the first total seen: turns of before are not played");
	Check(turn.Step(1.0f) == 0, "no change: no turn");
	const float eighth = 0.785398163f;
	Check(turn.Step(1.0f + eighth) == 8192, "an eighth of a turn to the right: 8192 of the engine's units");
	Check(turn.Step(1.0f) == -8192, "and back to the left");
	turn.Step(3.1f);
	const SInt32 across = turn.Step(-3.1f);
	Check(across > 860 && across < 875, "across the half turn where the total wraps: the short way");
	Check(turn.Applied() == -3.1f, "the total answered for is the last seen");
	turn.Forget();
	Check(turn.Step(0.5f) == 0, "forgotten: a new start");
}

}  // namespace

int main() {
	Bindings();
	Keys();
	Stick();
	Changes();
	Turning();
	std::printf("%s\n", g_failed == 0 ? "all checks passed" : "CHECKS FAILED");
	return g_failed == 0 ? 0 : 1;
}
