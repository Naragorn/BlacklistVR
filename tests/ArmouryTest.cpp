// Which of the runtime's guns is the game's weapon, and when the game is asked
// to take another (vr/Armoury.h).

#include <cstdio>

#include "vr/Armoury.h"

using namespace blvr;
using namespace blvr::vr;
using blvr::vr::chasm::LinkGun;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

LinkGun Gun(UInt32 flags) {
	LinkGun gun;
	gun.flags = flags;
	return gun;
}

void Kinds() {
	std::printf("The game's categories and the runtime's guns\n");
	Check(CategoryOf(chasm::kGunPistol) == kCategoryPistol && CategoryOf(chasm::kGunRifle) == kCategoryLong, "each gun its category");
	Check(CategoryOf(chasm::kGunNone) == kCategoryNone && CategoryOf(7) == kCategoryNone, "nothing else has one");
	Check(GunKindOf(kCategoryPistol) == chasm::kGunPistol && GunKindOf(kCategoryLong) == chasm::kGunRifle, "and back");
	Check(GunKindOf(3) == chasm::kGunNone, "the special weapon has no gun of the runtime's yet");
	Check(GunsCarried(true, true, true) == (chasm::kGunPistol | chasm::kGunRifle), "both carried: both guns");
	Check(GunsCarried(true, true, false) == chasm::kGunPistol, "no long gun in the loadout: none over the shoulder");
	Check(GunsCarried(true, false, false) == chasm::kGunNone, "nothing carried: no gun");
	Check(GunsCarried(false, false, false) == chasm::kGunPistol, "the inventory not read: the pistol, as before");
}

void Hands() {
	std::printf("The gun in a hand\n");
	const LinkGun holstered = Gun(chasm::kGunHolstered), right = Gun(chasm::kGunHeldRight), left = Gun(chasm::kGunHeldLeft);
	Check(GunInHand(&holstered, &holstered) == chasm::kGunNone, "both in their holsters: none");
	Check(GunInHand(nullptr, nullptr) == chasm::kGunNone, "no guns: none");
	Check(GunInHand(&right, &holstered) == chasm::kGunPistol, "the pistol drawn");
	Check(GunInHand(&holstered, &right) == chasm::kGunRifle, "the long gun drawn");
	Check(GunInHand(&left, nullptr) == chasm::kGunPistol, "the pistol in the left hand");
	Check(GunInHand(&left, &right) == chasm::kGunRifle, "one in each hand: the firing hand's");
	Check(GunInHand(&right, &left) == chasm::kGunPistol, "the other way round too");
}

void Swap() {
	std::printf("The game follows the hand\n");
	WeaponSwap swap;
	SwapStep step = swap.Step(kCategoryNone, kCategoryPistol, 1000);
	Check(!step.live && step.ask == kCategoryNone, "no gun in a hand: nothing asked, nothing live");
	step = swap.Step(kCategoryPistol, kCategoryPistol, 1000);
	Check(step.live && step.ask == kCategoryNone, "the pistol drawn, the game holds its pistol: live, nothing asked");
	step = swap.Step(kCategoryLong, kCategoryPistol, 2000);
	Check(!step.live && step.ask == kCategoryLong, "the long gun drawn: the game is asked for it, the shots wait");
	step = swap.Step(kCategoryLong, kCategoryPistol, 2100);
	Check(!step.live && step.ask == kCategoryNone, "asked once: not again in the next tick");
	step = swap.Step(kCategoryLong, kCategoryNone, 2300);
	Check(!step.live && step.ask == kCategoryNone, "the game between its weapons: still waiting");
	step = swap.Step(kCategoryLong, kCategoryLong, 2900);
	Check(step.live && step.ask == kCategoryNone, "the game holds the long gun: live");

	std::printf("A game that does not swap\n");
	swap.Step(kCategoryPistol, kCategoryLong, 10000);
	UInt32 asks = 1, gaveUp = 0;
	bool live = false;
	for (UInt32 t = 10050; t < 20000; t += 50) {
		const SwapStep s = swap.Step(kCategoryPistol, kCategoryLong, t);
		asks += s.ask != kCategoryNone ? 1 : 0;
		live |= s.live;
		gaveUp += s.gaveUp ? 1 : 0;
	}
	Check(!live, "never live while the game holds another weapon");
	Check(asks == kSwapAsksMost, "asked again now and then, as often as it is asked at most");
	Check(gaveUp == 1, "then given up, once, for the log");
	step = swap.Step(kCategoryLong, kCategoryLong, 20000);
	Check(step.live, "the other gun drawn, which the game holds: live again");
	step = swap.Step(kCategoryPistol, kCategoryLong, 20100);
	Check(step.ask == kCategoryPistol, "the pistol drawn again later: asked anew");

	std::printf("Another gun drawn while the game swaps\n");
	WeaponSwap other;
	other.Step(kCategoryLong, kCategoryPistol, 0);
	step = other.Step(kCategoryPistol, kCategoryNone, 100);
	Check(step.ask == kCategoryPistol && !step.live, "the pistol drawn before the swap ended: the game is asked for the pistol at once");
	Check(other.Asking() == kCategoryPistol, "and that is what it waits for");
}

}  // namespace

int main() {
	Kinds();
	Hands();
	Swap();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
