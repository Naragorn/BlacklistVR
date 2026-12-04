#include "vr/LeanCoverGame.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "vr/ChasmSpace.h"
#include "vr/FigureMoveGame.h"
#include "vr/GazeHooks.h"
#include "vr/LeanCover.h"
#include "vr/Runtime.h"

namespace blvr::vr {
namespace {

using game::Field;
using game::Vector;

// thiscall on the pawn, ret 10h (game/Sites.h, CoverSearch).
using CoverSearchFn = void(__thiscall*)(void* pawn, void* coverObject, int mode, const Vector* way, int immediate);

CoverSearchFn g_search = nullptr;
LeanCover g_lean;
bool g_pressing = false;

// The player's head over the hips, the engine's x and y, metres; false where
// the runtime gives no body.
bool LeanNow(float unitsPerMetre, float& x, float& y) {
	chasm::LinkBody body;
	EngineAxes head, hips;
	if (!RuntimeBody(body) || !TrackingInEngineNow(chasm::FromLink(body.joints[chasm::joint::kHead]), head) ||
	    !TrackingInEngineNow(chasm::FromLink(body.joints[chasm::joint::kHips]), hips) || !(unitsPerMetre > 0.0f)) {
		return false;
	}
	x = (head.location.x - hips.location.x) / unitsPerMetre;
	y = (head.location.y - hips.location.y) / unitsPerMetre;
	return true;
}

// The game's own cover probe along (x, y): whether it found a wall to take
// cover at. Its flag is cleared first, so a find of before is not taken
// for one now.
bool Probe(void* pawn, float x, float y) {
	if (!mem::Readable(pawn, game::kPawnCoverFlags + sizeof(UInt32))) {
		return false;
	}
	UInt32& flags = Field<UInt32>(pawn, game::kPawnCoverFlags);
	flags &= ~game::kCoverFound;
	const Vector way{x, y, 0.0f};
	g_search(pawn, static_cast<char*>(pawn) + game::kPawnCover, 1, &way, 1);
	return (flags & game::kCoverFound) != 0;
}

}  // namespace

void InstallLeanCover(const game::SiteTable& sites, const Settings& settings) {
	if (!settings.leanCover) {
		return;
	}
	g_search = reinterpret_cast<CoverSearchFn>(sites.Get(game::Site::CoverSearch));
	BLVR_LOG(g_search != nullptr ? "Cover: [VR] LeanCover - in first person leaning on a wall takes cover"
	                             : "Cover: the game's cover probe is not found - leaning takes no cover");
}

void UpdateLeanCover(const Settings& settings, bool follows, void* figure, void* viewport) {
	if (g_search == nullptr) {
		return;
	}
	LeanInput in;
	in.nowMs = GetTickCount();
	const Move move = FigureMoveNow(figure);
	void* controller = viewport != nullptr && mem::Readable(viewport, game::kViewportActor + sizeof(void*))
	                       ? Field<void*>(viewport, game::kViewportActor)
	                       : nullptr;
	const bool share = controller != nullptr && mem::Readable(controller, game::kControllerMoveShare + sizeof(float));
	in.known = settings.firstPerson && follows && figure != nullptr && (move == Move::Moving || move == Move::Cover) &&
	           LeanNow(settings.worldUnitsPerMetre, in.leanX, in.leanY);
	in.inCover = move == Move::Cover;
	in.walking = share && Field<float>(controller, game::kControllerMoveShare) > 0.05f;
	const LeanStep step = g_lean.Step(in);
	if (step.probe) {
		const bool wall = Probe(figure, step.dirX, step.dirY);
		g_lean.Probed(wall, in.nowMs);
		BLVR_LOG("Cover: the player leans (%.2f %.2f m) - the game's probe that way finds %s", in.leanX, in.leanY,
		         wall ? "a wall: the cover button is pressed" : "no wall");
	}
	if (step.press && !g_pressing && in.inCover) {
		BLVR_LOG("Cover: the player leans away from the wall (%.2f %.2f m) - the cover button is pressed", in.leanX, in.leanY);
	}
	g_pressing = step.press;
}

bool LeanCoverPressing() { return g_pressing; }

}  // namespace blvr::vr
