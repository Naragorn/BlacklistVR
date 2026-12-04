// The gun the runtime's hand holds, as the game's shots (vr/HandGun.h).

#include <cmath>
#include <cstdio>

#include "vr/HandGun.h"

using namespace blvr;
using namespace blvr::vr;
using blvr::vr::chasm::LinkGun;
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
bool Near(Vec3 a, Vec3 b) { return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z); }

LinkGun Gun(UInt32 generation, UInt32 shots, UInt32 rounds = 15, UInt32 flags = chasm::kGunHeldRight | chasm::kGunTracking) {
	LinkGun gun;
	gun.generation = generation;
	gun.shots = shots;
	gun.rounds = rounds;
	gun.flags = flags;
	return gun;
}

void Shots() {
	std::printf("The shots the runtime counts\n");
	ShotLedger ledger;
	LinkGun gun = Gun(1, 5);
	Check(ledger.Step(&gun) == 0, "the first count seen: shots of before are not fired");
	Check(ledger.Step(&gun) == 0, "no change: no shot");
	gun.shots = 6;
	Check(ledger.Step(&gun) == 1, "one more: one shot");
	gun.shots = 8;
	Check(ledger.Step(&gun) == 2, "two more between two ticks: two shots");
	gun.shots = 40;
	Check(ledger.Step(&gun) == kShotsWaiting, "a jump: no more than a few at once");
	gun.shots = 0;
	Check(ledger.Step(&gun) == 0, "the count fell - a gun made anew whose number the plugin has not yet: a new start");
	gun.shots = 1;
	Check(ledger.Step(&gun) == 1, "and counted on from there");
	LinkGun anew = Gun(2, 3);
	Check(ledger.Step(&anew) == 0, "the gun registered anew: its count is a new start");
	anew.shots = 4;
	Check(ledger.Step(&anew) == 1, "then its shots count");
	Check(ledger.Step(nullptr) == 0, "no gun: no shot");
	anew.shots = 9;
	Check(ledger.Step(&anew) == 0, "a gun again: what was fired meanwhile is not fired later");
	// Two guns registered alike (each counts its registrations itself): the
	// other gun's count is no shot of this one's.
	LinkGun rifle = Gun(2, 12);
	rifle.kind = chasm::kGunRifle;
	Check(ledger.Step(&rifle) == 0, "the other gun, of the same registration and more shots: a new start, not three shots");
	rifle.shots = 13;
	Check(ledger.Step(&rifle) == 1, "then its own shots count");
}

void Trigger() {
	std::printf("The game's trigger for a shot\n");
	ShotKeys keys;
	Check(!keys.Update(0, 1000), "no shot: up");
	Check(keys.Update(1, 1010), "a shot: down at once");
	Check(keys.Update(0, 1010 + kShotDownMs - 1), "down for its time");
	Check(!keys.Update(0, 1010 + kShotDownMs), "then up");
	Check(!keys.Update(0, 5000), "and stays up");

	Check(keys.Update(2, 6000), "two shots: the first at once");
	Check(!keys.Update(0, 6000 + kShotDownMs), "up between them");
	Check(!keys.Update(0, 6000 + kShotDownMs + kShotGapMs - 1), "for the gap's time - the game has to see the trigger let go");
	Check(keys.Update(0, 6000 + kShotDownMs + kShotGapMs), "then the second");
	Check(!keys.Update(0, 6000 + 2 * kShotDownMs + kShotGapMs), "and up");
	Check(!keys.Update(0, 6000 + 2 * kShotDownMs + 2 * kShotGapMs), "no third");

	Check(keys.Update(1, 7000), "a shot ...");
	Check(!keys.Update(1, 7000 + kShotDownMs), "one more while the first is down: up first,");
	Check(keys.Update(0, 7000 + kShotDownMs + kShotGapMs), "then its own press");
	keys.Update(0, 8000);

	Check(keys.Update(50, 9000), "many at once ...");
	UInt32 presses = 1;
	bool was = true;
	for (UInt32 t = 9001; t < 12000; ++t) {
		const bool down = keys.Update(0, t);
		presses += down && !was ? 1 : 0;
		was = down;
	}
	Check(presses == kShotsWaiting, "are no more presses than may wait");

	Check(keys.Update(3, 20000), "shots waiting ...");
	keys.Forget();
	Check(!keys.Update(0, 20001) && !keys.Update(0, 20500), "forgotten: up, and none of them comes");

	Check(keys.Update(1, 0xFFFFFFF0u), "a press begun just before the clock wraps");
	Check(keys.Update(0, 0x00000010u), "is still down just after");
	Check(!keys.Update(0, 0x00000010u + kShotDownMs), "and up when its time is over");
}

void Magazine() {
	std::printf("A magazine seated\n");
	ReloadWatch watch;
	LinkGun gun = Gun(1, 0, 15);
	Check(!watch.Step(&gun), "the first rounds seen: no reload");
	gun.rounds = 3;
	Check(!watch.Step(&gun), "rounds spent: none");
	gun.rounds = 0;
	Check(!watch.Step(&gun), "the magazine empty or out: none");
	gun.rounds = 15;
	Check(watch.Step(&gun), "rounds again: a magazine was seated - the game reloads");
	Check(!watch.Step(&gun), "once");
	LinkGun anew = Gun(2, 0, 15);
	gun.rounds = 2;
	watch.Step(&gun);
	Check(!watch.Step(&anew), "the gun registered anew comes full: no reload");
	Check(!watch.Step(nullptr), "no gun: none");
	anew.rounds = 15;
	Check(!watch.Step(&anew), "a gun again: a new start");
}

void Keys() {
	std::printf("The pad's keys for the gun\n");
	GunKeys keys;
	LinkGun gun = Gun(1, 0, 15);
	Check(keys.Update(&gun, 1000) == 0, "a gun in the hand, nothing fired: nothing down");
	gun.shots = 1;
	gun.rounds = 14;
	Check(keys.Update(&gun, 1010) == GunKeyBit(pad::kRightTrigger), "a shot: the right trigger");
	Check(keys.Update(&gun, 1010 + kShotDownMs) == 0, "and up again");
	gun.rounds = 0;
	keys.Update(&gun, 3000);
	gun.rounds = 15;
	Check(keys.Update(&gun, 3010) == GunKeyBit(pad::kRightStick), "a magazine seated: the right stick pressed (the game's reload)");
	Check(keys.Update(&gun, 3010 + kPulseMs - 1) == GunKeyBit(pad::kRightStick), "for a pulse's time");
	Check(keys.Update(&gun, 3010 + kPulseMs) == 0, "then up");
	gun.shots = 2;
	Check(keys.Update(&gun, 5000) == GunKeyBit(pad::kRightTrigger), "a shot ...");
	Check(keys.Update(nullptr, 5001) == 0, "the gun gone: everything up");
	Check(keys.Update(&gun, 5002) == 0 && keys.Update(&gun, 5200) == 0, "back: nothing left over");

	std::printf("The long gun fired on at the game's rate: a press a round\n");
	GunKeys autoKeys;
	LinkGun automatic = Gun(1, 0, 60);
	automatic.kind = chasm::kGunRifle;
	autoKeys.Update(&automatic, 1000);
	UInt32 presses = 0;
	bool down = false;
	// 13.3 rounds a second (75 ms apart) for a second, a tick every 8 ms.
	for (UInt32 t = 1000; t <= 2100; t += 8) {
		automatic.shots = t < 2000 ? (t - 1000) / 75 + 1 : 14;
		const bool now = autoKeys.Update(&automatic, t) == GunKeyBit(pad::kRightTrigger);
		presses += now && !down ? 1 : 0;
		down = now;
	}
	Check(presses == 14, "fourteen shots, fourteen presses: none dropped, none run together");
	Check(kLongGunShotDownMs + ShotGapMs(chasm::kGunRifle) < 75, "a press and its gap within the time between the game's rounds");
	Check(ShotGapMs(chasm::kGunPistol) == kShotGapMs, "the pistol's gap as measured");

	std::printf("The long gun's trigger\n");
	GunKeys rifleKeys;
	LinkGun rifle = Gun(1, 0, 60);
	rifle.kind = chasm::kGunRifle;
	rifleKeys.Update(&rifle, 1000);
	rifle.shots = 1;
	Check(rifleKeys.Update(&rifle, 1010) == GunKeyBit(pad::kRightTrigger), "a shot: the right trigger");
	Check(rifleKeys.Update(&rifle, 1010 + kLongGunShotDownMs) == 0,
	      "up after a shorter press: the game's long gun fires on while its trigger is held (two rounds a press of 80 ms)");
	Check(kLongGunShotDownMs < kShotDownMs && ShotDownMs(chasm::kGunPistol) == kShotDownMs &&
	          ShotDownMs(chasm::kGunRifle) == kLongGunShotDownMs,
	      "the pistol's press as measured, the long gun's shorter");
}

void Aim() {
	std::printf("The gun's line as a pose\n");
	LinkHands hands;
	Pose pose;
	Check(!GunAimPose(hands, pose), "no gun in the hand: no line");
	hands.flags = chasm::kHandsWeapon;
	hands.sightOrigin[0] = 0.2f, hands.sightOrigin[1] = 1.4f, hands.sightOrigin[2] = 0.5f;
	hands.aimDir[0] = 0.0f, hands.aimDir[1] = 0.0f, hands.aimDir[2] = 1.0f;
	Check(GunAimPose(hands, pose), "a gun in the hand: a line");
	Check(Near(pose.back, {0.0f, 0.0f, 1.0f}) && Near(pose.right, {1.0f, 0.0f, 0.0f}) && Near(pose.up, {0.0f, 1.0f, 0.0f}),
	      "the framework's forward is the plugin's: its back axis the other way");
	Check(Near(pose.position, {0.2f, 1.4f, -0.5f}), "the sight's place, its z turned round");
	hands.aimDir[0] = 1.0f, hands.aimDir[2] = 0.0f;
	GunAimPose(hands, pose);
	Check(Near(pose.back, {-1.0f, 0.0f, 0.0f}) && Near(YawOf(pose), -1.57079633f), "pointed to the right: a quarter turn to the right");
	hands.aimDir[0] = 0.0f, hands.aimDir[1] = 0.6f, hands.aimDir[2] = 0.8f;
	GunAimPose(hands, pose);
	Check(Near(pose.back, {0.0f, -0.6f, 0.8f}) && Near(pose.right, {1.0f, 0.0f, 0.0f}) && Near(pose.up, {0.0f, 0.8f, 0.6f}),
	      "pointed upwards: tilted, and level across - a gun held askew does not tilt the aim");
	hands.aimDir[0] = 0.0f, hands.aimDir[1] = 0.0f, hands.aimDir[2] = 3.0f;
	GunAimPose(hands, pose);
	Check(Near(pose.back, {0.0f, 0.0f, 1.0f}), "a line of another length: the same");
	hands.aimDir[2] = 0.0f;
	Check(!GunAimPose(hands, pose), "no direction: no line");
	hands.aimDir[1] = 1.0f;
	Check(GunAimPose(hands, pose) && Near(pose.back, {0.0f, -1.0f, 0.0f}) && Near(pose.right, {1.0f, 0.0f, 0.0f}),
	      "straight up: still a pose");
	hands.aimDir[1] = NAN;
	Check(!GunAimPose(hands, pose), "not a number: no line");
}

Pose Line(float up) {
	Pose pose;
	pose.back = {0.0f, -up, 1.0f};
	pose.position = {0.1f, 1.4f, -0.3f};
	return pose;
}

void Steady() {
	std::printf("The gun's line through a shot\n");
	SteadyAim aim;
	Check(Near(aim.Step(Line(0.0f), 3, 1, false).back, Line(0.0f).back) && !aim.Holding(), "the first line seen: as it is");
	Check(Near(aim.Step(Line(0.1f), 3, 1, false).back, Line(0.1f).back), "the gun moves: the line follows");
	Check(Near(aim.Step(Line(0.4f), 4, 1, false).back, Line(0.1f).back) && aim.Holding(),
	      "a shot counted, the runtime's line kicked with it: the line of before the shot");
	Check(Near(aim.Step(Line(0.6f), 4, 1, true).back, Line(0.1f).back), "the game's trigger down for it: still that line");
	Check(Near(aim.Step(Line(0.7f), 5, 1, true).back, Line(0.1f).back), "a second shot meanwhile: still the first's line");
	Check(Near(aim.Step(Line(0.5f), 5, 1, true).back, Line(0.1f).back) && aim.Holding(), "its press waits or is down: still");
	Check(Near(aim.Step(Line(0.3f), 5, 1, false).back, Line(0.3f).back) && !aim.Holding(), "the trigger up, nothing waits: the line as it is");
	Check(Near(aim.Step(Line(0.2f), 5, 1, false).back, Line(0.2f).back), "and follows again");

	aim.Step(Line(0.9f), 6, 1, false);
	Check(Near(aim.Step(Line(0.8f), 6, 1, false).back, Line(0.8f).back) && !aim.Holding(),
	      "a shot that gets no press of the trigger: kept for its tick only");

	aim.Step(Line(0.0f), 6, 1, false);
	Check(Near(aim.Step(Line(0.5f), 9, 2, false).back, Line(0.5f).back) && !aim.Holding(),
	      "a gun registered anew: its count is a start, not a shot");
	Check(Near(aim.Step(Line(0.6f), 2, 2, false).back, Line(0.6f).back) && !aim.Holding(), "a count that fell: a start too");
	aim.Step(Line(0.0f), 3, 2, false);
	aim.Step(Line(0.0f), 3, 2, true);
	Check(Near(aim.Step(Line(0.7f), 0, 3, true).back, Line(0.7f).back) && !aim.Holding(),
	      "anew while a line is kept: let go");

	aim.Step(Line(0.1f), 4, 3, false);
	aim.Forget();
	Check(Near(aim.Step(Line(0.9f), 8, 3, true).back, Line(0.9f).back) && !aim.Holding(), "forgotten: the next count is a start");

	ShotKeys keys;
	Check(!keys.Busy(), "a trigger with nothing to do is not busy");
	keys.Update(2, 1000);
	Check(keys.Busy(), "down for a shot: busy");
	keys.Update(0, 1000 + kShotDownMs);
	Check(keys.Busy(), "up, a shot still waits: busy");
	keys.Update(0, 1000 + kShotDownMs + kShotGapMs);
	Check(keys.Busy(), "down for the second: busy");
	keys.Update(0, 1000 + 2 * kShotDownMs + kShotGapMs);
	Check(!keys.Busy(), "up and nothing waits: not busy");
	GunKeys gunKeys;
	LinkGun gun = Gun(1, 0);
	gunKeys.Update(&gun, 2000);
	Check(!gunKeys.Busy(), "a gun that fires nothing: not busy");
	gun.shots = 1;
	gunKeys.Update(&gun, 2010);
	Check(gunKeys.Busy(), "a shot's press: busy");
	gunKeys.Update(nullptr, 2020);
	Check(!gunKeys.Busy(), "no gun any more: not busy");
}

bool Near(const game::Vector& a, float x, float y, float z) {
	return std::fabs(a.x - x) < 0.01f && std::fabs(a.y - y) < 0.01f && std::fabs(a.z - z) < 0.01f;
}

void Trace() {
	std::printf("Where the aim's trace starts\n");
	const game::Vector base{1000.0f, 2000.0f, 300.0f};
	Pose head;
	Pose sight;
	sight.position = {0.15f, -0.25f, -0.40f};  // 15 cm to the right, 25 below, 40 ahead of the reference
	Check(Near(TraceStart(base, 0.0f, false, sight, head, 100.0f), 1000.0f, 2000.0f, 300.0f), "no gun aims: the view's place");
	Check(Near(TraceStart(base, 0.0f, true, sight, head, 100.0f), 1040.0f, 2015.0f, 275.0f),
	      "a gun aims: its sight - ahead is the engine's x, right its y, up its z");
	Check(Near(TraceStart(base, 1.57079633f, true, sight, head, 100.0f), 985.0f, 2040.0f, 275.0f),
	      "the view turned a quarter: the sight's place turns with it");
	Check(Near(TraceStart(base, 0.0f, true, sight, head, 50.0f), 1020.0f, 2007.5f, 287.5f), "another scale of the world");
	Check(Near(TraceStart(base, 0.0f, true, sight, head, 0.0f), 1000.0f, 2000.0f, 300.0f), "no scale: the view's place");
	head.position = {0.0f, 0.1f, 0.2f};
	sight.position = {0.15f, -0.15f, -0.20f};
	Check(Near(TraceStart(base, 0.0f, true, sight, head, 100.0f), 1020.0f, 2015.0f, 285.0f),
	      "the head leant: the sight is where it is in the room, not by the head");
	sight.position = {0.0f, 0.1f, 0.2f - kGunReach};
	Check(Near(TraceStart(base, 0.0f, true, sight, head, 100.0f), 1000.0f + (kGunReach - 0.2f) * 100.0f, 2000.0f, 310.0f),
	      "at arm's length and more from the head, still within reach: the sight");
	sight.position = {0.0f, 0.1f, 0.2f - kGunReach - 0.01f};
	Check(Near(TraceStart(base, 0.0f, true, sight, head, 100.0f), 1000.0f, 2000.0f, 300.0f),
	      "further from the head than a hand reaches: not a gun in a hand - the view's place");
	sight.position = {NAN, 0.0f, 0.0f};
	Check(Near(TraceStart(base, 0.0f, true, sight, head, 100.0f), 1000.0f, 2000.0f, 300.0f), "not a number: the view's place");

	Check(Near(DistanceFromLine({10.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}), 0.0f), "a point on a line is 0 from it");
	Check(Near(DistanceFromLine({10.0f, 3.0f, 4.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}), 5.0f), "3 beside and 4 above: 5");
	Check(Near(DistanceFromLine({10.0f, 3.0f, 4.0f}, {0.0f, 0.0f, 0.0f}, {7.0f, 0.0f, 0.0f}), 5.0f), "a direction of any length");
	Check(Near(DistanceFromLine({1.0f, 2.0f, 2.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}), 3.0f), "no direction: from the line's start");
}

void Wanted() {
	std::printf("Which guns the runtime's hands get\n");
	const UInt32 both = chasm::kGunPistol | chasm::kGunRifle;
	Check(GunWanted(chasm::kStateInGame | chasm::kStatePlayerRig, both) == both, "the runtime's own body in the game: the guns the game carries");
	Check(GunWanted(chasm::kStateInGame | chasm::kStatePlayerRig, chasm::kGunPistol) == chasm::kGunPistol, "the pistol alone");
	Check(GunWanted(chasm::kStateInGame, both) == chasm::kGunNone, "the game's own figure: none - an object would bring the runtime's body");
	Check(GunWanted(chasm::kStatePlayerRig | chasm::kStateMenu, both) == both, "a menu over it: kept");
	Check(GunWanted(0, both) == chasm::kGunNone, "nothing: none");
}

}  // namespace

int main() {
	Shots();
	Trigger();
	Magazine();
	Keys();
	Aim();
	Steady();
	Trace();
	Wanted();
	std::printf("%s\n", g_failed == 0 ? "all checks passed" : "CHECKS FAILED");
	return g_failed == 0 ? 0 : 1;
}
