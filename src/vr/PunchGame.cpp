#include "vr/PunchGame.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "vr/ChasmSpace.h"
#include "vr/GazeHooks.h"
#include "vr/Punch.h"
#include "vr/Runtime.h"

namespace blvr::vr {
namespace {

using game::Field;
using game::Vector;
using mem::Readable;

using GetEngineFn = void*(__cdecl*)();
// AEPawn::Kill (game/EngineLayout.h, kPawnKillSlot): thiscall, ret 1Ch.
using KillFn = void(__thiscall*)(void* victim, void* killer, UInt32 damageClass, const UInt32* details, void* source, int reaction,
                                  int flag8, int flag100);

GetEngineFn g_getEngine = nullptr;
bool g_wanted = false;
float g_unitsPerMetre = 100.0f;

constexpr UInt32 kMostGuards = 64;
constexpr float kNearMetres = 3.0f;  // only guards this near the figure are looked at

// The guards near the figure, awake: their actors and places.
UInt32 GuardsNear(void* figure, void** actors, Vector* places) {
	void* engine = g_getEngine != nullptr ? g_getEngine() : nullptr;
	if (engine == nullptr || figure == nullptr || !Readable(engine, game::kEngineLevel + sizeof(void*))) {
		return 0;
	}
	void* level = Field<void*>(engine, game::kEngineLevel);
	if (level == nullptr || !Readable(level, game::kLevelActorCount + sizeof(UInt32))) {
		return 0;
	}
	void** all = Field<void**>(level, game::kLevelActors);
	const UInt32 count = Field<UInt32>(level, game::kLevelActorCount);
	if (all == nullptr || count > 100000 || !Readable(all, count * sizeof(void*))) {
		return 0;
	}
	const Vector at = Field<Vector>(figure, game::kActorLocation);
	const float within = kNearMetres * g_unitsPerMetre;
	UInt32 found = 0;
	for (UInt32 i = 0; i < count && found < kMostGuards; ++i) {
		void* actor = all[i];
		if (actor == nullptr || actor == figure || !Readable(actor, game::kPawnStateFlags + sizeof(UInt32))) {
			continue;
		}
		const bool npc = (Field<UInt32>(actor, game::kActorFlags) & game::kActorIsNpc) != 0;
		const bool down = (Field<UInt32>(actor, game::kActorDeadFlags) & game::kActorDead) != 0 ||
		                  (Field<UInt32>(actor, game::kPawnStateFlags) & game::kPawnUnconscious) != 0;
		const Vector place = Field<Vector>(actor, game::kActorLocation);
		const float dx = place.x - at.x, dy = place.y - at.y, dz = place.z - at.z;
		if (npc && !down && dx * dx + dy * dy + dz * dz <= within * within) {
			actors[found] = actor;
			places[found] = place;
			++found;
		}
	}
	return found;
}

// The runtime's fists in the engine's space.
UInt32 Fists(Vector* out) {
	chasm::LinkBody body;
	if (!RuntimeBody(body)) {
		return 0;
	}
	UInt32 count = 0;
	for (const UInt32 joint : {chasm::joint::kLeftHand, chasm::joint::kRightHand}) {
		EngineAxes hand;
		if (TrackingInEngineNow(chasm::FromLink(body.joints[joint]), hand)) {
			out[count++] = hand.location;
		}
	}
	return count;
}

}  // namespace

void InstallPunch(const game::SiteTable& sites, const Settings& settings) {
	if (!settings.punchKnockOut) {
		return;
	}
	g_getEngine = reinterpret_cast<GetEngineFn>(sites.Get(game::Site::GetEngine));
	g_unitsPerMetre = settings.worldUnitsPerMetre;
	g_wanted = g_getEngine != nullptr;
	BLVR_LOG(g_wanted ? "Punch: [VR] PunchKnockOut - a strike at a guard knocks it out, without the takedown"
	                  : "Punch: the game's engine is not found - a strike is the game's takedown button as before");
}

bool PunchWanted() { return g_wanted; }

bool PunchKnockOut(void* figure) {
	if (!g_wanted) {
		return false;
	}
	void* actors[kMostGuards];
	Vector places[kMostGuards];
	Vector fists[2];
	const UInt32 guards = GuardsNear(figure, actors, places);
	const UInt32 fistCount = Fists(fists);
	const int struck = StruckGuard(fists, fistCount, places, guards, g_unitsPerMetre);
	if (struck < 0) {
		BLVR_LOG("Punch: a strike, %u guard(s) awake within %.0f m, none at a fist - the game's takedown button", guards, kNearMetres);
		return false;
	}
	void* victim = actors[struck];
	void** vtable = *static_cast<void***>(victim);
	if (!Readable(vtable, game::kPawnKillSlot + sizeof(void*))) {
		return false;
	}
	const KillFn kill = reinterpret_cast<KillFn>(vtable[game::kPawnKillSlot / sizeof(void*)]);
	const UInt32 details = kKnockOutDetails;
	kill(victim, figure, game::kDamageTakedown, &details, nullptr, 1, 0, 0);
	BLVR_LOG("Punch: a strike at a guard (%p at %.0f %.0f %.0f) - knocked out the game's way, without the takedown", victim,
	         places[struck].x, places[struck].y, places[struck].z);
	return true;
}

}  // namespace blvr::vr
