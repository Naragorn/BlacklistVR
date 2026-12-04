#include "vr/GameAmmoGame.h"

#include "core/Log.h"
#include "core/Readable.h"
#include "game/Rtti.h"
#include "vr/Armoury.h"

namespace blvr::vr {
namespace {

// int ClipSize(): thiscall on a weapon's ammunition holder (game/Sites.h).
using ClipSizeFn = int(__thiscall*)(void* holder);
// void RequestWeapon(APawn*, int category): cdecl (game/Sites.h).
using RequestWeaponFn = void(__cdecl*)(void* pawn, int category);

ClipSizeFn g_clipSize = nullptr;
RequestWeaponFn g_requestWeapon = nullptr;
game::GameImage g_image;

// The game's memory for vr/GameAmmo.h: a pointer found there may be stale.
struct GameMemory {
	bool Word(UInt32 address, UInt32& value) const {
		const void* at = reinterpret_cast<const void*>(address);
		if (!mem::Readable(at, sizeof(UInt32))) {
			return false;
		}
		value = *static_cast<const UInt32*>(at);
		return true;
	}
};

// The class name for the log; game/Rtti.h leaves the object's first word to
// the caller.
const char* ClassOf(UInt32 object) {
	const void* at = reinterpret_cast<const void*>(object);
	const char* name = object != 0 && mem::Readable(at, sizeof(UInt32)) ? game::ClassNameOf(at, g_image.base, g_image.end) : nullptr;
	return name != nullptr ? name : "?";
}

// One weapon's counts as the runtime is told them, with its clip size. The
// game asks the clip size of the holder of the weapon in the hand with every
// shot (0x00E00640); of a weapon not in the hand it reads the same fields
// (READ: 0x00DFF1F0 reads only the holder, its weapon and its upgrades).
AmmoCounts CountsOf(const AmmoHeld& held, int& capacity) {
	capacity = held.read && g_clipSize != nullptr ? g_clipSize(reinterpret_cast<void*>(held.holder)) : 0;
	return AmmoOf(held, capacity);
}

// What was read for one gun, in the log whenever any of it changes (the
// first few dozen times a gun).
struct Said {
	AmmoHeld held;
	int capacity = -1;
	UInt32 lines = 0;
};

void Say(const char* gun, Said& said, const AmmoHeld& held, int capacity, const AmmoCounts& told) {
	if (said.lines >= 40 || (held.read == said.held.read && held.weapon == said.held.weapon && held.holder == said.held.holder &&
	                         held.magazine == said.held.magazine && held.reserve == said.held.reserve &&
	                         held.chambered == said.held.chambered && capacity == said.capacity)) {
		return;
	}
	++said.lines;
	if (!held.read) {
		BLVR_LOG("Ammo: %s - nothing read: no such weapon, or none of its holder's entries is the loaded kind's", gun);
	} else if (held.weapon != said.held.weapon || held.holder != said.held.holder) {
		BLVR_LOG("Ammo: %s - the weapon %08X (%s), its ammunition holder %08X (%s)", gun, held.weapon, ClassOf(held.weapon), held.holder,
		         ClassOf(held.holder));
	}
	if (held.read) {
		BLVR_LOG("Ammo: %s - %d round(s) in the magazine%s, %d in reserve, a clip size of %d - the runtime is told %u, %s, %u, %u", gun,
		         held.magazine, held.chambered ? " and one in the chamber" : "", held.reserve, capacity, told.magazine,
		         told.chambered ? "chambered" : "none chambered", told.reserve, told.capacity);
	}
	said.held = held;
	said.capacity = capacity;
}

// How a gun fires, in the log when it changes (the first dozen times).
void SayFire(const char* gun, const FireTold& fire) {
	static FireTold s_pistol, s_long;
	static UInt32 s_lines = 0;
	FireTold& said = gun[4] == 'p' ? s_pistol : s_long;
	if (s_lines >= 12 || (fire.known == said.known && fire.automatic == said.automatic && fire.roundsPerSecond == said.roundsPerSecond)) {
		return;
	}
	++s_lines;
	said = fire;
	if (fire.known) {
		BLVR_LOG("Weapons: %s fires %s, %.1f rounds a second", gun, fire.automatic ? "on while its trigger is held" : "a round a pull",
		         fire.roundsPerSecond);
	} else {
		BLVR_LOG("Weapons: how %s fires is not read", gun);
	}
}

void SayLoadout(bool read, const Loadout& loadout) {
	static bool s_read = false;
	static Loadout s_loadout;
	static UInt32 s_lines = 0;
	if (s_lines >= 40 || (read == s_read && loadout.inHand == s_loadout.inHand && loadout.weapons[0] == s_loadout.weapons[0] &&
	                      loadout.weapons[1] == s_loadout.weapons[1] && loadout.weapons[2] == s_loadout.weapons[2])) {
		return;
	}
	++s_lines;
	if (!read) {
		BLVR_LOG("Weapons: the inventory is not read - the runtime gets the pistol alone");
	} else {
		BLVR_LOG("Weapons: the slots hold %08X (%s), %08X (%s), %08X (%s); in the hand the slot %d's", loadout.weapons[0],
		         ClassOf(loadout.weapons[0]), loadout.weapons[1], ClassOf(loadout.weapons[1]), loadout.weapons[2],
		         ClassOf(loadout.weapons[2]), loadout.inHand);
	}
	s_read = read;
	s_loadout = loadout;
}

}  // namespace

void InstallGameAmmo(const game::GameImage& image, const game::SiteTable& sites) {
	g_image = image;
	g_clipSize = reinterpret_cast<ClipSizeFn>(sites.Get(game::Site::ClipSize));
	g_requestWeapon = reinterpret_cast<RequestWeaponFn>(sites.Get(game::Site::RequestWeapon));
	if (g_clipSize == nullptr) {
		BLVR_LOG("Ammo: the game's clip size is not found - the runtime's guns keep their own count");
	}
	if (g_requestWeapon == nullptr) {
		BLVR_LOG("Weapons: the game's weapon request is not found - a gun drawn by the runtime's hand does not change the game's weapon");
	}
}

GameArmoury GameArmouryNow(void* figure) {
	GameArmoury armoury;
	const GameMemory memory;
	const UInt32 pawn = reinterpret_cast<UInt32>(figure);
	armoury.read = LoadoutOf(memory, pawn, armoury.loadout);
	SayLoadout(armoury.read, armoury.loadout);
	static Said s_pistol, s_long;
	int capacity = 0;
	// Without the loadout the pistol is the weapon in the hand, as before.
	const AmmoHeld pistol = armoury.read ? AmmoOfWeapon(memory, armoury.loadout.Weapon(kCategoryPistol)) : AmmoInHand(memory, pawn);
	armoury.pistol = CountsOf(pistol, capacity);
	armoury.pistolFire = FireToTell(FireOf(memory, pistol.holder));
	Say("the pistol", s_pistol, pistol, capacity, armoury.pistol);
	SayFire("the pistol", armoury.pistolFire);
	if (armoury.read && armoury.loadout.Weapon(kCategoryLong) != 0) {
		const AmmoHeld longGun = AmmoOfWeapon(memory, armoury.loadout.Weapon(kCategoryLong));
		armoury.longGun = CountsOf(longGun, capacity);
		armoury.longGunFire = FireToTell(FireOf(memory, longGun.holder));
		Say("the long gun", s_long, longGun, capacity, armoury.longGun);
		SayFire("the long gun", armoury.longGunFire);
	}
	return armoury;
}

bool RequestWeapon(void* figure, int category) {
	if (g_requestWeapon == nullptr || figure == nullptr) {
		return false;
	}
	g_requestWeapon(figure, category);
	return true;
}

}  // namespace blvr::vr
