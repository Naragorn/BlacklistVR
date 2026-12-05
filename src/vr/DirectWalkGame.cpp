#include "vr/DirectWalkGame.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "core/Readable.h"
#include "core/TapStub.h"
#include "game/EngineLayout.h"
#include "vr/DirectWalk.h"
#include "vr/FigureBonesGame.h"
#include "vr/FigureMoveGame.h"
#include "vr/TrialKeysGame.h"

namespace blvr::vr {
namespace {

using game::Field;
using game::Vector;

bool g_tapped = false;

// Told by the game's thread each tick, read in the tap (any thread): plain
// words, each whole.
void* volatile g_pawn = nullptr;        // the figure walked so, or null: the game's own walk
void* volatile g_controller = nullptr;  // its controller, whose MoveDirection took the stick
volatile float g_fullSpeed = 0.0f;      // engine units a second
volatile LONG g_facing = -1;            // the yaw the figure is turned to as it walks; -1: its own turn

// For the log: the last velocity the game set and the one put in its place,
// and how often.
volatile LONG g_puts = 0;
Vector g_gameSaid{0.0f, 0.0f, 0.0f};
Vector g_put{0.0f, 0.0f, 0.0f};
float g_share = 0.0f;

void __cdecl RootVelocityTap(mem::TapContext* context) {
	void* pawn = g_pawn;
	void* controller = g_controller;
	if (pawn == nullptr || controller == nullptr || context->esi == 0) {
		return;
	}
	void* model = reinterpret_cast<void*>(context->esi);
	if (Field<void*>(model, game::kModelPawn) != pawn) {
		return;
	}
	Vector& velocity = Field<Vector>(pawn, game::kPawnVelocity);
	const float* direction = &Field<float>(controller, game::kControllerMoveDirection);
	const float share = Field<float>(controller, game::kControllerMoveShare);
	const Vector put = DirectVelocity(velocity, direction[0], direction[1], share, g_fullSpeed);
	g_gameSaid = velocity;
	g_put = put;
	g_share = share;
	velocity = put;
	// Facing where the player's body faces, at once: the animation's turn
	// towards the way it walks (its root's turn, applied just before, at
	// 0x009B2A06) is not waited for.
	const LONG facing = g_facing;
	if (facing >= 0) {
		Field<game::Rotator>(pawn, game::kActorRotation).yaw = facing;
	}
	InterlockedIncrement(&g_puts);
}

void SayWalk(bool active) {
	static bool s_active = false;
	if (active != s_active) {
		s_active = active;
		BLVR_LOG("Walk: %s", active ? "the stick walks the figure at once (it walks, in first person)"
		                            : "the figure's own walk (third person, a directed shot, or another move than walking)");
	}
	static DWORD s_said = 0;
	const DWORD now = GetTickCount();
	if (now - s_said < 5000) {
		return;
	}
	s_said = now;
	const LONG puts = InterlockedExchange(&g_puts, 0);
	if (puts != 0) {
		BLVR_LOG("Walk: in 5 s the velocity was set %ld time(s); the last: the game's (%.0f %.0f %.0f), put (%.0f %.0f %.0f), the "
		         "stick's share %.2f",
		         puts, g_gameSaid.x, g_gameSaid.y, g_gameSaid.z, g_put.x, g_put.y, g_put.z, g_share);
	}
}

}  // namespace

void InstallDirectWalk(const game::SiteTable& sites, const Settings& settings) {
	if (!settings.directWalk && !TrialKeyFor(settings, "VR.DirectWalk")) {
		return;
	}
	g_tapped = mem::InstallTap("RootVelocity", sites.Get(game::Site::RootVelocity), game::kRootVelocitySite,
	                           sizeof(game::kRootVelocitySite), &RootVelocityTap);
	BLVR_LOG(g_tapped ? "Walk: [VR] DirectWalk - in first person the stick walks the figure at once, %.1f m/s at the full stick"
	                  : "Walk: the point between the figure's root motion and its physics is not tapped - it walks as the game has it",
	         settings.directWalkSpeed);
}

void UpdateDirectWalk(const Settings& settings, bool follows, void* figure, void* viewport) {
	if (!g_tapped) {
		return;
	}
	const bool walks = WalkDirectly(settings.directWalk, settings.firstPerson, follows, FigureMoveNow(figure));
	void* controller = viewport != nullptr && mem::Readable(viewport, game::kViewportActor + sizeof(void*))
	                       ? Field<void*>(viewport, game::kViewportActor)
	                       : nullptr;
	const bool active = walks && figure != nullptr && controller != nullptr &&
	                    mem::Readable(controller, game::kControllerMoveShare + sizeof(float));
	g_fullSpeed = settings.directWalkSpeed * settings.worldUnitsPerMetre;
	SInt32 yaw = 0;
	g_facing = active && FigureFacingNow(yaw) ? yaw : -1;
	g_controller = active ? controller : nullptr;
	g_pawn = active ? figure : nullptr;
	SayWalk(active);
}

}  // namespace blvr::vr
