// Checks what the runtime is told of the game's ammunition (vr/GameAmmo.h):
// the counts read the way the game's own getters read them, and what of them
// is taken.

#include <cstdio>
#include <cstring>
#include <map>

#include "vr/GameAmmo.h"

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

bool Is(const AmmoCounts& counts, UInt32 magazine, bool chambered, UInt32 reserve, UInt32 capacity) {
	return counts.magazine == magazine && counts.chambered == chambered && counts.reserve == reserve && counts.capacity == capacity;
}

// The game's memory as vr/GameAmmo.h reads it: words at addresses, and
// nothing readable elsewhere.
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
	void Put(UInt32 address, UInt32 value) { words[address] = value; }
};

constexpr UInt32 kPawn = 0x25000000;
constexpr UInt32 kWeapon = 0x2BF094C8;
constexpr UInt32 kHolder = 0x2BEDF3D0;
constexpr UInt32 kKind = 0x23001000;
constexpr UInt32 kEntries = 0x2BF0A378;
constexpr UInt32 kPistolKey = 0x128BE;

// The pistol at the mission's start, as run chasm-linux-game-ammo of 17:28
// read it: 12 in the magazine, one in the chamber, 23 in reserve.
FakeMemory Pistol() {
	FakeMemory memory;
	memory.Put(kPawn + game::kPawnItemInHand, kWeapon);
	memory.Put(kWeapon + game::kWeaponAmmo, kHolder);
	memory.Put(kHolder + game::kAmmoWeapon, kWeapon);
	memory.Put(kHolder + game::kAmmoLoaded, kKind);
	memory.Put(kKind + game::kAmmoKindKey, kPistolKey);
	memory.Put(kHolder + game::kAmmoEntries, kEntries);
	memory.Put(kHolder + game::kAmmoEntryCount, 1);
	memory.Put(kHolder + game::kAmmoFlags, game::kAmmoFlagChambered);
	memory.Put(kEntries, kPistolKey);
	memory.Put(kEntries + game::kAmmoEntryMagazine, 12);
	memory.Put(kEntries + game::kAmmoEntryReserve, 23);
	return memory;
}

bool Holds(const AmmoHeld& held, SInt32 magazine, bool chambered, SInt32 reserve) {
	return held.read && held.weapon == kWeapon && held.holder == kHolder && held.magazine == magazine &&
	       held.chambered == chambered && held.reserve == reserve;
}

void TestRead() {
	std::printf("The counts read as the game reads them\n");
	Check(Holds(AmmoInHand(Pistol(), kPawn), 12, true, 23), "the pistol: 12 in the magazine, one in the chamber, 23 in reserve");

	FakeMemory others = Pistol();
	others.Put(kHolder + game::kAmmoFlags, 0x41 | game::kAmmoFlagChambered);
	FakeMemory othersOnly = Pistol();
	othersOnly.Put(kHolder + game::kAmmoFlags, 0x41);
	Check(Holds(AmmoInHand(others, kPawn), 12, true, 23) && Holds(AmmoInHand(othersOnly, kPawn), 12, false, 23),
	      "the holder's bit 5 is told apart from its other bits");

	// The crossbow's way: an entry for each kind, the loaded one found by
	// its key wherever it stands.
	FakeMemory kinds = Pistol();
	kinds.Put(kHolder + game::kAmmoEntryCount, 3);
	kinds.Put(kEntries, 0x111);
	kinds.Put(kEntries + game::kAmmoEntryMagazine, 1);
	kinds.Put(kEntries + game::kAmmoEntryReserve, 2);
	kinds.Put(kEntries + 12, kPistolKey);
	kinds.Put(kEntries + 12 + game::kAmmoEntryMagazine, 4);
	kinds.Put(kEntries + 12 + game::kAmmoEntryReserve, 5);
	kinds.Put(kEntries + 24, 0x333);
	kinds.Put(kEntries + 24 + game::kAmmoEntryMagazine, 7);
	kinds.Put(kEntries + 24 + game::kAmmoEntryReserve, 8);
	Check(Holds(AmmoInHand(kinds, kPawn), 4, true, 5), "of three kinds the loaded one's entry");

	FakeMemory empty = Pistol();
	empty.Put(kEntries + game::kAmmoEntryMagazine, 0);
	empty.Put(kEntries + game::kAmmoEntryReserve, 0);
	empty.Put(kHolder + game::kAmmoFlags, 0);
	Check(Holds(AmmoInHand(empty, kPawn), 0, false, 0), "nothing left is read as nothing left");
}

void TestNotRead() {
	std::printf("Where the game's counts are not there: nothing read\n");
	Check(!AmmoInHand(Pistol(), 0).read, "no pawn");
	const auto without = [](UInt32 address) {
		FakeMemory memory = Pistol();
		memory.words.erase(address);
		return !AmmoInHand(memory, kPawn).read;
	};
	const auto with = [](UInt32 address, UInt32 value) {
		FakeMemory memory = Pistol();
		memory.Put(address, value);
		return !AmmoInHand(memory, kPawn).read;
	};
	Check(with(kPawn + game::kPawnItemInHand, 0), "nothing in the hand");
	Check(with(kWeapon + game::kWeaponAmmo, 0), "a weapon without a holder");
	Check(with(kHolder + game::kAmmoWeapon, 0x12345678), "a holder that is another weapon's, or no holder at all");
	Check(with(kHolder + game::kAmmoLoaded, 0), "no kind loaded");
	Check(with(kKind + game::kAmmoKindKey, 0x999), "no entry for the loaded kind");
	Check(with(kHolder + game::kAmmoEntryCount, 0) && with(kHolder + game::kAmmoEntries, 0), "no entries");
	Check(with(kHolder + game::kAmmoEntryCount, kAmmoMostKinds + 1) && with(kHolder + game::kAmmoEntryCount, 0x80000000u),
	      "more entries than any weapon has kinds");
	const UInt32 read[] = {kPawn + game::kPawnItemInHand,
	                       kWeapon + game::kWeaponAmmo,
	                       kHolder + game::kAmmoWeapon,
	                       kHolder + game::kAmmoLoaded,
	                       kKind + game::kAmmoKindKey,
	                       kHolder + game::kAmmoEntries,
	                       kHolder + game::kAmmoEntryCount,
	                       kHolder + game::kAmmoFlags,
	                       kEntries,
	                       kEntries + game::kAmmoEntryMagazine,
	                       kEntries + game::kAmmoEntryReserve};
	bool each = true;
	for (const UInt32 address : read) {
		each = each && without(address);
	}
	Check(each, "any word on the way that cannot be read");
}

void TestTold() {
	std::printf("What the runtime is told of what was read\n");
	FakeMemory unchambered = Pistol();
	unchambered.Put(kHolder + game::kAmmoFlags, 0);
	Check(Is(AmmoOf(AmmoInHand(Pistol(), kPawn), 12), 12, true, 23, 12), "the pistol's counts and its clip size");
	Check(Is(AmmoOf(AmmoInHand(unchambered, kPawn), 12), 12, false, 23, 12), "none in the chamber");
	Check(Is(AmmoOf(AmmoInHand(Pistol(), 0), 12), 0, false, 0, 0), "nothing read: not known now");
	Check(Is(AmmoOf(AmmoInHand(Pistol(), kPawn), 0), 0, false, 0, 0), "no clip size: not known now");
}

void TestCounts() {
	std::printf("A gun's counts\n");
	Check(Is(AmmoToTell(true, 12, true, 23, 12), 12, true, 23, 12),
	      "a full magazine, one in the chamber, 23 in reserve (the pistol at the mission's start)");
	Check(Is(AmmoToTell(true, 0, false, 0, 12), 0, false, 0, 12), "nothing left at all is a count too");
	Check(Is(AmmoToTell(true, 0, true, 0, 12), 0, true, 0, 12), "the last round in the chamber");
	Check(Is(AmmoToTell(true, 200, true, 9999, 200), 200, true, 9999, 200), "the largest magazine and reserve taken");
}

void TestNotKnown() {
	std::printf("What is no gun's counts: not known now\n");
	Check(Is(AmmoToTell(false, 12, true, 23, 12), 0, false, 0, 0), "nothing read");
	Check(Is(AmmoToTell(true, 12, true, 23, 0), 0, false, 0, 0) && Is(AmmoToTell(true, 0, false, 0, -1), 0, false, 0, 0),
	      "no magazine");
	Check(Is(AmmoToTell(true, 12, true, 23, 201), 0, false, 0, 0), "a magazine larger than any gun's");
	Check(Is(AmmoToTell(true, 13, false, 23, 12), 0, false, 0, 0), "more in the magazine than it holds");
	Check(Is(AmmoToTell(true, -1, true, 23, 12), 0, false, 0, 0) && Is(AmmoToTell(true, 12, true, -1, 12), 0, false, 0, 0),
	      "a negative count");
	Check(Is(AmmoToTell(true, 12, true, 10000, 12), 0, false, 0, 0), "a reserve beyond any");
}

constexpr UInt32 kInventory = 0x26000000;
constexpr UInt32 kRifle = 0x2C000000;
constexpr UInt32 kSpecial = 0x2C100000;

// The loadout of the measured runs: the pistol in the second slot, and a
// long gun and a special weapon beside it.
FakeMemory Carried() {
	FakeMemory memory = Pistol();
	memory.Put(kPawn + game::kPawnInventory, kInventory);
	memory.Put(kInventory + game::kInventoryWeapons, kRifle);
	memory.Put(kInventory + game::kInventoryWeapons + 4, kWeapon);
	memory.Put(kInventory + game::kInventoryWeapons + 8, kSpecial);
	return memory;
}

void TestLoadout() {
	std::printf("The weapons the pawn carries\n");
	Loadout loadout;
	Check(LoadoutOf(Carried(), kPawn, loadout) && loadout.Weapon(1) == kRifle && loadout.Weapon(2) == kWeapon &&
	          loadout.Weapon(3) == kSpecial,
	      "each slot's weapon by its category");
	Check(loadout.inHand == 2, "the pistol in the hand is the second slot's");
	FakeMemory rifle = Carried();
	rifle.Put(kPawn + game::kPawnItemInHand, kRifle);
	Check(LoadoutOf(rifle, kPawn, loadout) && loadout.inHand == 1, "the long gun in the hand: the first slot's");
	FakeMemory none = Carried();
	none.Put(kPawn + game::kPawnItemInHand, 0);
	Check(LoadoutOf(none, kPawn, loadout) && loadout.inHand == 0, "nothing in the hand");
	FakeMemory gadget = Carried();
	gadget.Put(kPawn + game::kPawnItemInHand, 0x2D000000);
	Check(LoadoutOf(gadget, kPawn, loadout) && loadout.inHand == 0, "something of no slot in the hand (a gadget)");
	FakeMemory empty = Carried();
	empty.Put(kInventory + game::kInventoryWeapons, 0);
	Check(LoadoutOf(empty, kPawn, loadout) && loadout.Weapon(1) == 0 && loadout.inHand == 2, "an empty slot");
	Check(loadout.Weapon(0) == 0 && loadout.Weapon(4) == 0, "no category beyond the three");
	FakeMemory unread = Carried();
	unread.words.erase(kInventory + game::kInventoryWeapons + 8);
	Check(!LoadoutOf(unread, kPawn, loadout) && loadout.Weapon(1) == 0, "a slot that cannot be read: nothing known");
	Check(!LoadoutOf(Pistol(), kPawn, loadout), "no inventory: nothing known");
	Check(!LoadoutOf(Carried(), 0, loadout), "no pawn: nothing known");

	std::printf("A weapon not in the hand\n");
	FakeMemory both = Carried();
	both.Put(kRifle + game::kWeaponAmmo, kHolder + 0x1000);
	both.Put(kHolder + 0x1000 + game::kAmmoWeapon, kRifle);
	both.Put(kHolder + 0x1000 + game::kAmmoLoaded, kKind);
	both.Put(kHolder + 0x1000 + game::kAmmoEntries, kEntries + 0x100);
	both.Put(kHolder + 0x1000 + game::kAmmoEntryCount, 1);
	both.Put(kHolder + 0x1000 + game::kAmmoFlags, 0);
	both.Put(kEntries + 0x100, kPistolKey);
	both.Put(kEntries + 0x100 + game::kAmmoEntryMagazine, 30);
	both.Put(kEntries + 0x100 + game::kAmmoEntryReserve, 90);
	const AmmoHeld rifleAmmo = AmmoOfWeapon(both, kRifle);
	Check(rifleAmmo.read && rifleAmmo.magazine == 30 && rifleAmmo.reserve == 90 && !rifleAmmo.chambered && rifleAmmo.weapon == kRifle,
	      "read from its own holder while the pistol is in the hand");
	Check(AmmoInHand(both, kPawn).magazine == 12, "the one in the hand still the pistol's");
	Check(!AmmoOfWeapon(both, 0).read, "no weapon: nothing read");
	both.Put(kHolder + 0x1000 + game::kAmmoWeapon, kWeapon);
	Check(!AmmoOfWeapon(both, kRifle).read, "a holder of another weapon's: nothing read");
}

void TestFire() {
	std::printf("A weapon's fire mode and the time between its shots\n");
	constexpr UInt32 kData = 0x2BEE0000;
	FakeMemory memory = Pistol();
	memory.Put(kHolder + game::kAmmoData, kData);
	memory.Put(kHolder + game::kAmmoFireMode, 0xABCDEF02);  // the byte is the low one: 2, automatic
	const float shot = 0.075f;  // 800 rounds a minute
	UInt32 bits = 0;
	std::memcpy(&bits, &shot, sizeof(bits));
	memory.Put(kData + game::kAmmoDataShotTime, bits);
	FireHeld fire = FireOf(memory, kHolder);
	Check(fire.read && fire.mode == 2 && fire.shotSeconds == shot, "the holder's mode byte and its data's time between shots");
	Check(FireToTell(fire).automatic && FireToTell(fire).roundsPerSecond > 13.3f && FireToTell(fire).roundsPerSecond < 13.4f,
	      "automatic, at 13.3 rounds a second");
	memory.Put(kHolder + game::kAmmoFireMode, 1);
	Check(!FireToTell(FireOf(memory, kHolder)).automatic && FireToTell(FireOf(memory, kHolder)).known, "mode 1: one round a pull");
	memory.Put(kHolder + game::kAmmoFireMode, 3);
	Check(!FireToTell(FireOf(memory, kHolder)).automatic, "mode 3, a burst: one pull, not held (not given to the runtime yet)");
	memory.Put(kHolder + game::kAmmoFireMode, 2);
	const float never = 5.0f;
	std::memcpy(&bits, &never, sizeof(bits));
	memory.Put(kData + game::kAmmoDataShotTime, bits);
	Check(!FireToTell(FireOf(memory, kHolder)).known, "a time between shots no gun has: not known");
	memory.words.erase(kData + game::kAmmoDataShotTime);
	Check(!FireOf(memory, kHolder).read && !FireToTell(FireOf(memory, kHolder)).known, "a word that cannot be read: nothing");
	Check(!FireOf(memory, 0).read, "no holder: nothing");
}

}  // namespace

int main() {
	TestFire();
	TestLoadout();
	TestCounts();
	TestNotKnown();
	TestRead();
	TestNotRead();
	TestTold();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
