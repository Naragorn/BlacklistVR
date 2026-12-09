// The game's weapon in the player's hand: what belongs to it, and the tally of
// where its place is worked out (vr/HandWeapon.h).

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <map>

#include "game/EngineLayout.h"
#include "vr/HandWeapon.h"

namespace {

using namespace blvr;
using namespace blvr::vr;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

// The game's memory, as far as a test fills it: words by their address.
struct FakeMemory {
	std::map<UInt32, UInt32> words;
	bool Word(UInt32 address, UInt32& value) const {
		const auto found = words.find(address);
		if (found == words.end()) {
			return false;
		}
		value = found->second;
		return true;
	}
	void List(UInt32 at, UInt32 data, std::initializer_list<UInt32> entries) {
		words[at] = data;
		words[at + 4] = static_cast<UInt32>(entries.size());
		UInt32 i = 0;
		for (UInt32 entry : entries) {
			words[data + 4 * i++] = entry;
		}
	}
};

bool Same(const FigureParts& parts, std::initializer_list<UInt32> actors) {
	if (parts.count != actors.size()) {
		return false;
	}
	UInt32 i = 0;
	for (UInt32 actor : actors) {
		if (parts.actor[i++] != actor) {
			return false;
		}
	}
	return true;
}

void InHand() {
	std::printf("What is in the hand\n");
	const UInt32 pawn = 0x1000, weapon = 0x2000;
	FakeMemory memory;
	Check(Same(InHandParts(memory, pawn), {}), "a pawn that cannot be read: nothing");
	Check(Same(InHandParts(memory, 0), {}), "no pawn: nothing");
	memory.words[pawn + game::kPawnItemInHand] = 0;
	Check(Same(InHandParts(memory, pawn), {}), "an empty hand: nothing");
	memory.words[pawn + game::kPawnItemInHand] = weapon;
	Check(Same(InHandParts(memory, pawn), {weapon}), "a weapon in the hand whose list cannot be read: the weapon");
	memory.List(weapon + game::kWeaponAttachments, 0x3000, {0x2100, 0x2200, 0});
	Check(Same(InHandParts(memory, pawn), {weapon, 0x2100, 0x2200}), "and what is on it, a null entry left out");

	std::printf("A set without another\n");
	FigureParts all;
	for (UInt32 actor : {0x10u, 0x20u, 0x30u, 0x40u}) {
		all.Add(actor);
	}
	FigureParts kept;
	Check(Same(Without(all, kept), {0x10, 0x20, 0x30, 0x40}), "nothing to leave out: all of it");
	kept.Add(0x20);
	kept.Add(0x40);
	kept.Add(0x99);
	Check(Same(Without(all, kept), {0x10, 0x30}), "the ones named are left out, the order stays; one that is not there changes nothing");
	Check(Same(Without(FigureParts{}, kept), {}), "an empty set stays empty");
}

void Tally() {
	std::printf("Where the weapon's place is worked out\n");
	RootTally tally;
	// A root as the game hands it out: a quaternion, a place, a scale.
	const float at[10] = {0.1f, 0.2f, 0.3f, 0.9f, 1.0f, 2.0f, 3.0f, 1.0f, 1.0f, 1.0f};
	tally.Add(0, 0x401000, true, at);
	tally.Add(0, 0x401000, true, at);
	tally.Add(1, 0x402000, false, at);
	Check(tally.calls[0] == 2 && tally.calls[1] == 1 && tally.otherThread == 1, "counted by the tick's part and by the thread");
	Check(tally.callers == 2 && tally.caller[0] == 0x401000 && tally.callerCalls[0] == 2 && tally.caller[1] == 0x402000 &&
	          tally.callerCalls[1] == 1,
	      "and by who asked, each caller once");
	Check(tally.last[0] == 1.0f && tally.last[1] == 2.0f && tally.last[2] == 3.0f, "the last place is kept");
	Check(tally.turn[0] == 0.1f && tally.turn[1] == 0.2f && tally.turn[2] == 0.3f && tally.turn[3] == 0.9f, "and the last turn");
	const float other[10] = {0.0f, 0.0f, 0.0f, 1.0f, 7.0f, 8.0f, 9.0f, 1.0f, 1.0f, 1.0f};
	tally.Add(0, 0x401000, true, other);
	Check(tally.callerPlace[0][0] == 7.0f && tally.callerPlace[0][2] == 9.0f && tally.callerPlace[1][0] == 1.0f &&
	          tally.callerPlace[1][2] == 3.0f,
	      "each caller's own last place");
	tally = RootTally{};
	tally.Add(0, 0x401000, true, at);
	tally.Add(0, 0x401000, true, at);
	tally.Add(1, 0x402000, false, at);
	tally.Add(7, 0x402000, true, nullptr);
	Check(tally.calls[1] == 2 && tally.last[2] == 3.0f && tally.turn[3] == 0.9f,
	      "a part beyond the two is the second; no root given: the last stays");
	for (UInt32 i = 0; i < RootTally::kCallers + 3; ++i) {
		tally.Add(0, 0x500000 + i, true, at);
	}
	Check(tally.callers == RootTally::kCallers && tally.unlisted == 5, "more callers than the table holds are counted, not listed");
	Check(tally.calls[0] == 2 + RootTally::kCallers + 3, "and their calls count all the same");
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
bool Near(Vec3 a, Vec3 b) { return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z); }
bool Near(const game::Vector& a, const game::Vector& b) { return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z); }

void AtTheHand() {
	std::printf("The gun's own pose\n");
	chasm::LinkGun gun;
	Pose pose;
	pose.position = {9.0f, 9.0f, 9.0f};
	Check(!GunPose(gun, pose) && Near(pose.position, {9.0f, 9.0f, 9.0f}), "no state of a gun: none, and nothing written");
	gun.flags = chasm::kGunHeldRight;
	gun.pose.pos[0] = 0.2f;
	gun.pose.pos[1] = 1.0f;
	gun.pose.pos[2] = 0.3f;
	Check(!GunPose(gun, pose), "a pose that is not in tracking space: none");
	gun.flags = chasm::kGunTracking | chasm::kGunHolstered;
	Check(GunPose(gun, pose) && Near(pose.position, {0.2f, 1.0f, -0.3f}), "in its holster: its place, z turned round");
	Check(Near(pose.right, {1.0f, 0.0f, 0.0f}) && Near(pose.up, {0.0f, 1.0f, 0.0f}) && Near(pose.back, {0.0f, 0.0f, 1.0f}),
	      "not turned: the plugin's axes, the barrel away from the pose's back");
	// A quarter turn to the right about the framework's up (its +Z forward
	// goes to its +X): the barrel points to the plugin's +X.
	gun.flags = chasm::kGunTracking | chasm::kGunHeldRight;
	gun.pose.rot[0] = 0.0f;
	gun.pose.rot[1] = 0.70710678f;
	gun.pose.rot[2] = 0.0f;
	gun.pose.rot[3] = 0.70710678f;
	Check(GunPose(gun, pose) && Near(pose.back, {-1.0f, 0.0f, 0.0f}) && Near(pose.up, {0.0f, 1.0f, 0.0f}),
	      "in the hand, pointed to the right: the barrel along +x");

	std::printf("The model root's place\n");
	EngineAxes axes;
	axes.location = {100.0f, 200.0f, 300.0f};
	axes.forward = {0.0f, 1.0f, 0.0f};
	axes.right = {-1.0f, 0.0f, 0.0f};
	axes.up = {0.0f, 0.0f, 1.0f};
	Check(Near(RootPlace(axes, WeaponFit{}, 100.0f), {100.0f, 200.0f, 300.0f}), "no fit: the gun's own origin");
	Check(Near(RootPlace(axes, WeaponFit{0.1f, 0.02f, -0.03f}, 100.0f), {98.0f, 210.0f, 297.0f}),
	      "a fit: metres along the gun's axes, in the engine's units");
	Check(Near(RootPlace(axes, WeaponFit{0.1f, 0.02f, -0.03f}, 50.0f), {99.0f, 205.0f, 298.5f}), "by the world's scale");
}

// The axes of an actor with this rotation, as the engine has them.
void AxesOf(SInt32 pitch, SInt32 yaw, SInt32 roll, game::Vector& forward, game::Vector& right, game::Vector& up) {
	const float p = game::RotatorUnitsToRadians(pitch), y = game::RotatorUnitsToRadians(yaw), r = game::RotatorUnitsToRadians(roll);
	const float cp = std::cos(p), sp = std::sin(p), cy = std::cos(y), sy = std::sin(y), cr = std::cos(r), sr = std::sin(r);
	forward = {cp * cy, cp * sy, sp};
	right = {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
	up = {-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
}

// The same turn: a quaternion or its negative, within `slack`.
bool SameTurn(const float a[4], float x, float y, float z, float w, float slack) {
	const float dot = a[0] * x + a[1] * y + a[2] * z + a[3] * w;
	const float sign = dot < 0.0f ? -1.0f : 1.0f;
	return std::fabs(a[0] - sign * x) < slack && std::fabs(a[1] - sign * y) < slack && std::fabs(a[2] - sign * z) < slack &&
	       std::fabs(a[3] - sign * w) < slack;
}

void Turn() {
	std::printf("The root's turn, as the game has it\n");
	game::Vector forward, right, up;
	float q[4];
	AxesOf(0, 0, 0, forward, right, up);
	QuatOfAxes(forward, right, up, q);
	Check(SameTurn(q, 0.0f, 0.0f, 0.0f, 1.0f, 1e-5f), "not turned: no turn");
	// Measured pairs (run win-chasm-weapon-hand): the weapon standing still,
	// and three of it moving in the figure's hand.
	AxesOf(-2600, 26884, 773, forward, right, up);
	QuatOfAxes(forward, right, up, q);
	Check(SameTurn(q, -0.1296f, -0.0007f, 0.9537f, 0.2715f, 2e-4f), "the standing weapon of the run, to four places");
	AxesOf(-10893, 17570, -6932, forward, right, up);
	QuatOfAxes(forward, right, up, q);
	Check(SameTurn(q, 0.1635f, -0.5249f, -0.5029f, -0.6669f, 2e-4f), "the weapon in the hand, the figure standing");
	AxesOf(1447, 17555, -7317, forward, right, up);
	QuatOfAxes(forward, right, up, q);
	Check(SameTurn(q, -0.2769f, -0.2122f, -0.7145f, -0.6065f, 2e-4f), "the weapon while the figure aims");
	// Each branch of the reckoning: half turns about each axis.
	AxesOf(0, 32768, 0, forward, right, up);
	QuatOfAxes(forward, right, up, q);
	Check(SameTurn(q, 0.0f, 0.0f, 1.0f, 0.0f, 1e-4f), "a half turn of the heading: about z");
	AxesOf(0, 0, 32768, forward, right, up);
	QuatOfAxes(forward, right, up, q);
	Check(SameTurn(q, 1.0f, 0.0f, 0.0f, 0.0f, 1e-4f), "a half roll: about x");
	AxesOf(32768, 0, 0, forward, right, up);
	QuatOfAxes(forward, right, up, q);
	Check(SameTurn(q, 0.0f, 1.0f, 0.0f, 0.0f, 1e-4f), "a half turn of the pitch: about y");

	std::printf("The root at the gun\n");
	EngineAxes gun;
	gun.location = {100.0f, 200.0f, 300.0f};
	AxesOf(-2600, 26884, 773, gun.forward, gun.right, gun.up);
	const WeaponRoot root = RootOf(gun, WeaponFit{}, 100.0f);
	Check(SameTurn(root.turn, -0.1296f, -0.0007f, 0.9537f, 0.2715f, 2e-4f) && Near(root.place, {100.0f, 200.0f, 300.0f}),
	      "the gun's axes as the turn, the gun's origin as the place");
	gun.forward = {1.0f, 0.0f, 0.0f};
	gun.right = {0.0f, 1.0f, 0.0f};
	gun.up = {0.0f, 0.0f, 1.0f};
	Check(Near(RootOf(gun, WeaponFit{-0.0275f, 0.0f, -0.04f}, 100.0f).place, {97.25f, 200.0f, 296.0f}), "with the fit: at the grip");
}

void Steps() {
	std::printf("When the weapon is put at the gun\n");
	WeaponAtHand at;
	WeaponStep step = at.Tick(false, true);
	Check(!step.placed && !step.shown, "the figure is drawn: the weapon is in its hand, gun or not");
	step = at.Tick(true, false);
	Check(!step.placed && !step.shown, "first person without a gun: hidden with the figure, never put");
	step = at.Tick(true, true);
	Check(step.placed && step.shown, "first person with a gun: put there and drawn");
	bool held = true;
	for (UInt32 i = 0; i < kWeaponHoldTicks; ++i) {
		step = at.Tick(true, false);
		held = held && step.placed && !step.shown;
	}
	Check(held, "the gun gone: hidden at once, still put there while the hide may not have arrived");
	step = at.Tick(true, false);
	Check(!step.placed && !step.shown, "after that the root is the game's again");
	at.Tick(true, true);
	step = at.Tick(true, false);
	Check(step.placed, "a gun again and gone again: held anew");
	step = at.Tick(false, false);
	Check(!step.placed && !step.shown, "the figure drawn again: the weapon is back in its hand at once");
	step = at.Tick(true, false);
	Check(!step.placed, "and nothing is held over from before");
	std::printf("The weapon's offset, and a copy of it\n");
	const float record[3] = {7.58f, -2.61f, -0.87f}, copy[3] = {7.575f, -2.61f, -0.87f}, other[3] = {2.18f, -0.45f, -6.46f};
	Check(IsWeaponOffset(record, record, record), "the record's own floats: the weapon's");
	Check(IsWeaponOffset(copy, record, record), "a copy with its numbers: the weapon's");
	Check(!IsWeaponOffset(other, record, record), "another model's offset: not");
	Check(!IsWeaponOffset(copy, nullptr, record) && !IsWeaponOffset(nullptr, record, record), "no weapon in the hand, no offset: not");
	std::printf("The weapon in a drawn body's empty hand\n");
	Check(HandPartsHidden(true, true, false), "the body posed, the runtime gives no gun: the weapon and what is on it are not drawn");
	Check(!HandPartsHidden(true, true, true), "the weapon at the runtime's gun: drawn");
	Check(!HandPartsHidden(false, true, false), "the body not posed (third person, a film): the game's own, drawn");
	Check(!HandPartsHidden(true, false, false), "[VR] HandWeapon off: the game's own, drawn");
}

}  // namespace

int main() {
	InHand();
	AtTheHand();
	Turn();
	Steps();
	Tally();
	std::printf("%s\n", g_failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return g_failures == 0 ? 0 : 1;
}
