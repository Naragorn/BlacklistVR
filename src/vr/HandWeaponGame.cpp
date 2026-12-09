#include "vr/HandWeaponGame.h"

#include <cstdio>
#include <intrin.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "game/Rtti.h"
#include "vr/HandWeapon.h"
#include "vr/Runtime.h"

namespace blvr::vr {
namespace {

using game::Field;
using game::Vector;
using mem::Readable;

// cdecl, the caller cleans (game/Sites.h, AttachedRoot). `out`: a quaternion,
// a place, a scale - ten floats.
using RootFn = void(__cdecl*)(float* out, void* parentBone, const float* rootTurn, const float* offset, float scale);

RootFn g_root = nullptr;
bool g_log = false;
float g_lift = 0.0f;
bool g_atHand = false;
WeaponFit g_fit;
WeaponAtHand g_plan;       // the game's thread's
bool g_shown = false;      // the weapon is left out of the figure's hide (the game's thread's)
// Under g_lock: the root handed over at the tick's start, whether it is put,
// and how often it was since the last tick.
WeaponRoot g_target;
bool g_placed = false;
UInt32 g_puts = 0;
game::GameImage g_image;
SRWLOCK g_lock = SRWLOCK_INIT;
const float* volatile g_watch = nullptr;  // the offset the game hands in for the weapon in the hand
volatile float g_watchValue[3] = {};      // its numbers as the tick began: a copy of it is known by them
volatile LONG g_copies = 0;               // calls with a copy of it since the last tick
volatile LONG g_part = 0;                 // vr/HandWeapon.h, RootTally: the tick's part
volatile LONG g_allCalls = 0;
DWORD g_thread = 0;
RootTally g_tally;

void __cdecl RootHook(float* out, void* parentBone, const float* rootTurn, const float* offset, float scale) {
	g_root(out, parentBone, rootTurn, offset, scale);
	if (g_log) {
		InterlockedIncrement(&g_allCalls);
	}
	const float* watch = g_watch;
	const float value[3] = {g_watchValue[0], g_watchValue[1], g_watchValue[2]};
	if (out == nullptr || !IsWeaponOffset(offset, watch, value)) {
		return;
	}
	if (offset != watch) {
		InterlockedIncrement(&g_copies);
	}
	AcquireSRWLockExclusive(&g_lock);
	g_tally.Add(static_cast<UInt32>(g_part), reinterpret_cast<UInt32>(_ReturnAddress()), GetCurrentThreadId() == g_thread, out);
	out[6] += g_lift;  // the trial: the weapon in the hand that much higher
	if (g_placed) {
		for (UInt32 i = 0; i < 4; ++i) {
			out[i] = g_target.turn[i];
		}
		out[4] = g_target.place.x;
		out[5] = g_target.place.y;
		out[6] = g_target.place.z;
		++g_puts;
	}
	ReleaseSRWLockExclusive(&g_lock);
}

const char* ClassOf(const void* object) {
	const char* name = Readable(object, sizeof(void*)) ? game::ClassNameOf(object, g_image.base, g_image.end) : nullptr;
	return name != nullptr ? name : "?";
}

// The actor's animation model, where the actor has one.
void* ModelOf(void* actor) {
	if (actor == nullptr || !Readable(actor, game::kActorAnim + sizeof(void*))) {
		return nullptr;
	}
	void* anim = Field<void*>(actor, game::kActorAnim);
	if (anim == nullptr || !Readable(anim, game::kAnimModel + sizeof(void*))) {
		return nullptr;
	}
	void* model = Field<void*>(anim, game::kAnimModel);
	return model != nullptr && Readable(model, game::kModelAttach + sizeof(void*)) ? model : nullptr;
}

// How the actor's model hangs on another, where that can be read.
void* AttachOf(void* actor) {
	void* model = ModelOf(actor);
	void* attach = model != nullptr ? Field<void*>(model, game::kModelAttach) : nullptr;
	return attach != nullptr && Readable(attach, game::kAttachOffset + 3 * sizeof(float)) ? attach : nullptr;
}

void SayActor(const char* what, void* actor, void* pawnModel) {
	if (actor == nullptr || !Readable(actor, game::kActorBase + sizeof(void*))) {
		BLVR_LOG("Weapon: %s - none", what);
		return;
	}
	const Vector at = Field<Vector>(actor, game::kActorLocation);
	const game::Rotator turned = Field<game::Rotator>(actor, game::kActorRotation);
	void* base = Field<void*>(actor, game::kActorBase);
	void* model = ModelOf(actor);
	void* attach = AttachOf(actor);
	char hangs[200] = "no model that hangs on another";
	if (attach != nullptr) {
		const float* offset = reinterpret_cast<const float*>(static_cast<const char*>(attach) + game::kAttachOffset);
		void* parent = Field<void*>(attach, game::kAttachParent);
		std::snprintf(hangs, sizeof(hangs), "its model %p hangs in mode %d on model %p (%s) at bone %d, offset (%.2f %.2f %.2f)", model,
		              Field<SInt32>(attach, game::kAttachMode), parent, parent == pawnModel ? "the figure's" : "not the figure's",
		              Field<SInt32>(attach, game::kAttachBone), offset[0], offset[1], offset[2]);
	}
	BLVR_LOG("Weapon: %s %p (%s), draw type %u, base %p (%s), at (%.1f %.1f %.1f) turned (pitch %d yaw %d roll %d); %s", what, actor,
	         ClassOf(actor), static_cast<UInt32>(Field<UInt8>(actor, game::kActorDrawType)), base,
	         base != nullptr ? ClassOf(base) : "none", at.x, at.y, at.z, turned.pitch, turned.yaw, turned.roll, hangs);
}

// The first of what is on the weapon, with where it is: whether it follows
// the weapon.
void SayUpgrades(void* weapon) {
	if (!Readable(weapon, game::kWeaponAttachments + 2 * sizeof(UInt32))) {
		return;
	}
	void* const* list = Field<void* const*>(weapon, game::kWeaponAttachments);
	const UInt32 count = Field<UInt32>(weapon, game::kWeaponAttachments + 4);
	if (count == 0 || count > kListLimit || !Readable(list, count * sizeof(void*))) {
		BLVR_LOG("Weapon: nothing is on it (%u)", count);
		return;
	}
	for (UInt32 i = 0; i < count; ++i) {
		if (list[i] != nullptr) {
			BLVR_LOG("Weapon: %u thing(s) are on it; the first:", count);
			SayActor("on it", list[i], nullptr);
			return;
		}
	}
}

// What the game holds about the figure's weapons, and the tally since the
// last tick: once a second while a weapon is in the hand, a hundred times.
void Say(void* pawn, void* weapon, const RootTally& tally, UInt32 allCalls, UInt32 puts, const WeaponRoot& put, UInt32 tick) {
	static DWORD s_last = 0;
	static UInt32 s_said = 0;
	const DWORD now = GetTickCount();
	if (weapon == nullptr || s_said >= 100 || now - s_last < 1000) {
		return;
	}
	s_last = now;
	++s_said;
	void* pawnModel = ModelOf(pawn);
	SayActor("in the hand", weapon, pawnModel);
	void* inventory = Readable(pawn, game::kPawnInventory + sizeof(void*)) ? Field<void*>(pawn, game::kPawnInventory) : nullptr;
	if (inventory != nullptr && Readable(inventory, game::kInventoryWeapons + game::kInventoryWeaponCount * sizeof(void*))) {
		BLVR_LOG("Weapon: the inventory's chosen slots are %u and %u (tick %u)",
		         static_cast<UInt32>(Field<UInt8>(inventory, game::kInventorySelected)),
		         static_cast<UInt32>(Field<UInt8>(inventory, game::kInventorySelected + 1)), tick);
		for (UInt32 i = 0; i < game::kInventoryWeaponCount; ++i) {
			char what[24];
			std::snprintf(what, sizeof(what), "slot %u", i + 1);
			void* held = Field<void*>(inventory, game::kInventoryWeapons + 4 * i);
			if (held != weapon) {
				SayActor(what, held, pawnModel);
			} else {
				BLVR_LOG("Weapon: %s is the one in the hand", what);
				SayUpgrades(weapon);
			}
		}
	}
	char callers[420] = "";
	int at = 0;
	for (UInt32 i = 0; i < tally.callers && at < static_cast<int>(sizeof(callers)) - 60; ++i) {
		at += std::snprintf(callers + at, sizeof(callers) - at, "%s%08X x%u (%.1f %.1f %.1f)", i != 0 ? ", " : "", tally.caller[i],
		                    tally.callerCalls[i], tally.callerPlace[i][0], tally.callerPlace[i][1], tally.callerPlace[i][2]);
	}
	BLVR_LOG("Weapon: the place of the one in the hand was worked out %u time(s) between the tick's start and its renders and %u from the "
	         "renders before on (%u not on the game's thread; %u call(s) of the function in all); asked from %s%s (each with the place the game "
	         "gave it last); last at (%.1f %.1f "
	         "%.1f), quaternion (%.4f %.4f %.4f %.4f)%s",
	         tally.calls[0], tally.calls[1], tally.otherThread, allCalls, tally.callers != 0 ? callers : "nowhere",
	         tally.unlisted != 0 ? " and others" : "", tally.last[0], tally.last[1], tally.last[2], tally.turn[0], tally.turn[1],
	         tally.turn[2], tally.turn[3],
	         g_lift != 0.0f ? ", before the trial's lift" : "");
	if (g_atHand) {
		BLVR_LOG("Weapon: put at the runtime's gun %u time(s) since the tick before, at (%.1f %.1f %.1f), quaternion (%.4f %.4f %.4f "
		         "%.4f); %s",
		         puts, put.place.x, put.place.y, put.place.z, put.turn[0], put.turn[1], put.turn[2], put.turn[3],
		         g_shown ? "drawn apart from the figure" : "hidden with the figure, or the figure is drawn");
	}
}

}  // namespace

void InstallHandWeapon(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings) {
	g_image = image;
	bool known = false;
	const bool atHand = settings.handWeapon && RuntimeKindByName(settings.runtime, &known) == RuntimeKind::Chasm;
	if (!settings.weaponLog && settings.weaponLift == 0.0f && !atHand) {
		return;
	}
	if (!mem::InstallEntryDetour("AttachedRoot", sites.Get(game::Site::AttachedRoot), game::kAttachedRootEntry,
	                             sizeof(game::kAttachedRootEntry), reinterpret_cast<void*>(&RootHook),
	                             reinterpret_cast<void**>(&g_root))) {
		g_root = nullptr;
		BLVR_LOG("Weapon: the function that places an attached model is not hooked - nothing is logged or tried");
		return;
	}
	g_log = settings.weaponLog;
	g_lift = settings.weaponLift;
	g_atHand = atHand;
	g_fit = {settings.weaponAhead, settings.weaponRight, settings.weaponUp};
	BLVR_LOG("Weapon: the place of the weapon in the figure's hand is the plugin's to change ([VR] HandWeapon=%d on this runtime, the "
	         "model's root %.3f m ahead, %.3f to the right, %.3f up of the gun's origin; [Debug] WeaponLog=%d, WeaponLift=%.0f)%s%s",
	         g_atHand ? 1 : 0, g_fit.ahead, g_fit.right, g_fit.up, g_log ? 1 : 0, g_lift,
	         g_atHand ? " - in first person it is drawn where the runtime's gun is" : "",
	         g_lift != 0.0f ? " - it is drawn in first person, lifted by that many units" : "");
}

void HandWeaponAtTickStart(bool figureUnwanted, bool gunKnown, const EngineAxes& gun, float unitsPerMetre, bool longGun) {
	InterlockedExchange(&g_part, 0);
	if (g_root == nullptr || !g_atHand) {
		return;
	}
	const WeaponStep step = g_plan.Tick(figureUnwanted, gunKnown);
	static WeaponStep s_said;
	if (step.placed != s_said.placed || step.shown != s_said.shown) {
		s_said = step;
		BLVR_LOG("Weapon: the one in the hand is %s", step.shown    ? "put at the runtime's gun and drawn"
		                                              : step.placed ? "hidden again, its root still at the gun's last place"
		                                                            : "the game's to place");
	}
	g_shown = step.shown;
	AcquireSRWLockExclusive(&g_lock);
	if (gunKnown) {
		// The long gun's grip (chasm/src/gun.rs, rifle): 5 cm below its origin.
		const WeaponFit longGunFit{0.0f, 0.0f, -0.05f};
		g_target = RootOf(gun, longGun ? longGunFit : g_fit, unitsPerMetre);
	}
	g_placed = step.placed;
	ReleaseSRWLockExclusive(&g_lock);
}

void UpdateHandWeapon(void* pawn, UInt32 tick) {
	if (g_root == nullptr) {
		return;
	}
	g_thread = GetCurrentThreadId();
	AcquireSRWLockExclusive(&g_lock);
	const RootTally tally = g_tally;
	g_tally = RootTally{};
	const UInt32 puts = g_puts;
	const WeaponRoot put = g_target;
	g_puts = 0;
	ReleaseSRWLockExclusive(&g_lock);
	InterlockedExchange(&g_part, 1);
	const UInt32 allCalls = static_cast<UInt32>(InterlockedExchange(&g_allCalls, 0));
	void* weapon =
	    pawn != nullptr && Readable(pawn, game::kPawnItemInHand + sizeof(void*)) ? Field<void*>(pawn, game::kPawnItemInHand) : nullptr;
	void* attach = AttachOf(weapon);
	const float* watch = attach != nullptr ? reinterpret_cast<const float*>(static_cast<const char*>(attach) + game::kAttachOffset) : nullptr;
	for (UInt32 i = 0; watch != nullptr && i < 3; ++i) {
		g_watchValue[i] = watch[i];
	}
	g_watch = watch;
	const UInt32 copies = static_cast<UInt32>(InterlockedExchange(&g_copies, 0));
	static UInt32 s_copiesSaid = 0;
	if (g_log && copies != 0 && s_copiesSaid < 20) {
		++s_copiesSaid;
		BLVR_LOG("Weapon: %u of the calls since the tick before came with a copy of the weapon's offset, not the record's own", copies);
	}
	if (g_log && pawn != nullptr) {
		Say(pawn, weapon, tally, allCalls, puts, put, tick);
	}
}

bool HandWeaponShown() { return g_root != nullptr && (g_lift != 0.0f || g_shown); }

bool HandWeaponAtGun() { return g_root != nullptr && g_atHand; }

}  // namespace blvr::vr
