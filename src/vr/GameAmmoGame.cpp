#include "vr/GameAmmoGame.h"

#include "core/Log.h"
#include "core/Readable.h"
#include "game/Rtti.h"

namespace blvr::vr {
namespace {

// int ClipSize(): thiscall on a weapon's ammunition holder (game/Sites.h).
using ClipSizeFn = int(__thiscall*)(void* holder);

ClipSizeFn g_clipSize = nullptr;
game::GameImage g_image;

// The game's memory for vr/GameAmmo.h, AmmoInHand: a pointer found there may
// be stale.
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

// What was read and asked, in the log whenever any of it changes (the first
// few dozen times): the run that checks the path reads it there.
void Say(const AmmoHeld& held, int capacity, const AmmoCounts& told) {
	static AmmoHeld s_held;
	static int s_capacity = -1;
	static UInt32 s_said = 0;
	if (s_said >= 60 || (held.read == s_held.read && held.weapon == s_held.weapon && held.holder == s_held.holder &&
	                     held.magazine == s_held.magazine && held.reserve == s_held.reserve &&
	                     held.chambered == s_held.chambered && capacity == s_capacity)) {
		return;
	}
	++s_said;
	if (!held.read) {
		BLVR_LOG("Ammo: nothing read - no weapon in the hand, or none of its holder's entries is the loaded kind's");
	} else if (held.weapon != s_held.weapon || held.holder != s_held.holder) {
		BLVR_LOG("Ammo: the weapon in the hand %08X (%s), its ammunition holder %08X (%s)", held.weapon, ClassOf(held.weapon),
		         held.holder, ClassOf(held.holder));
	}
	if (held.read) {
		BLVR_LOG("Ammo: %d round(s) in the magazine%s, %d in reserve, a clip size of %d - the runtime is told %u, %s, %u, %u",
		         held.magazine, held.chambered ? " and one in the chamber" : "", held.reserve, capacity, told.magazine,
		         told.chambered ? "chambered" : "none chambered", told.reserve, told.capacity);
	}
	s_held = held;
	s_capacity = capacity;
}

}  // namespace

void InstallGameAmmo(const game::GameImage& image, const game::SiteTable& sites) {
	g_image = image;
	g_clipSize = reinterpret_cast<ClipSizeFn>(sites.Get(game::Site::ClipSize));
	if (g_clipSize == nullptr) {
		BLVR_LOG("Ammo: the game's clip size is not found - the runtime's gun keeps its own count");
	}
}

AmmoCounts GameAmmoNow(void* figure) {
	const AmmoHeld held = AmmoInHand(GameMemory{}, reinterpret_cast<UInt32>(figure));
	// Asked only of a holder whose weapon is the one in the hand: the game
	// asks it of the same object with every shot (0x00E00640).
	const int capacity = held.read && g_clipSize != nullptr ? g_clipSize(reinterpret_cast<void*>(held.holder)) : 0;
	const AmmoCounts told = AmmoOf(held, capacity);
	Say(held, capacity, told);
	return told;
}

}  // namespace blvr::vr
