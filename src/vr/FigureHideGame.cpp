#include "vr/FigureHideGame.h"

#include <cstdio>

#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "game/Rtti.h"
#include "vr/DirectWalkGame.h"
#include "vr/FigureBonesGame.h"
#include "vr/FigureCrouchGame.h"
#include "vr/GogglesGestureGame.h"
#include "vr/LeanCoverGame.h"
#include "vr/PunchGame.h"
#include "vr/FigureHide.h"
#include "vr/HandWeapon.h"
#include "vr/HandWeaponGame.h"
#include "vr/HudPieces.h"
#include "vr/Runtime.h"
#include "vr/TrialKeysGame.h"

namespace blvr::vr {
namespace {

using game::Field;
using mem::Readable;

// void (AActor*, UViewport*), cdecl (game/Sites.h).
using ActorViewportFn = void(__cdecl*)(void*, void*);

ActorViewportFn g_hide = nullptr;
ActorViewportFn g_show = nullptr;
game::GameImage g_image;
FigureHidden g_hidden;
FigureParts g_parts;       // what was hidden with the figure in the tick before
UInt32 g_partNotes = 0;    // how often the log told what the figure carries
UInt32 g_checkAtTick = 0;  // the tick in which the node's list is looked at; 0: no check due
bool g_checked = false;    // the hide was checked once this session

// The game's memory for vr/FigureHide.h, PartsOf: a pointer found there may
// be stale.
struct GameMemory {
	bool Word(UInt32 address, UInt32& value) const {
		const void* at = reinterpret_cast<const void*>(address);
		if (!Readable(at, sizeof(UInt32))) {
			return false;
		}
		value = *static_cast<const UInt32*>(at);
		return true;
	}
};

const char* ClassOf(const void* object) { return game::ClassNameOf(object, g_image.base, g_image.end); }

// Whether an address found in the game's lists is an object of the game with
// an actor's size still: the hide function reads its render node.
bool IsActor(UInt32 address) {
	const void* actor = reinterpret_cast<const void*>(address);
	return Readable(actor, game::kActorRenderNode + sizeof(void*)) && ClassOf(actor) != nullptr;
}

void Each(const FigureParts& parts, ActorViewportFn function, void* viewport) {
	for (UInt32 i = 0; i < parts.count; ++i) {
		if (IsActor(parts.actor[i])) {
			function(reinterpret_cast<void*>(parts.actor[i]), viewport);
		}
	}
}

// The actor where it is a figure. Its class is looked up when the actor or
// its class changes, not every tick.
void* FigureOf(void* actor) {
	static const void* s_actor = nullptr;
	static UInt32 s_class = 0;
	static bool s_figure = false;
	if (actor == nullptr || !Readable(actor, game::kActorRenderNode + sizeof(void*))) {
		return nullptr;
	}
	const UInt32 actorClass = Field<UInt32>(actor, 0);
	if (actor != s_actor || actorClass != s_class) {
		s_actor = actor;
		s_class = actorClass;
		s_figure = IsFigureClass(ClassOf(actor));
	}
	return s_figure ? actor : nullptr;
}

// What the figure carries, by class - the first times the set changes.
void NoteParts(const FigureParts& parts, UInt32 tick) {
	constexpr UInt32 kNotes = 6;
	if (g_partNotes >= kNotes) {
		return;
	}
	++g_partNotes;
	char text[700] = {};
	int at = 0;
	for (UInt32 i = 0; i < parts.count && at < static_cast<int>(sizeof(text)) - 80; ++i) {
		const void* actor = reinterpret_cast<const void*>(parts.actor[i]);
		const char* name = IsActor(parts.actor[i]) ? ClassOf(actor) : "(not an actor - left alone)";
		at += std::snprintf(text + at, sizeof(text) - at, "%s%.60s", i != 0 ? ", " : "", name);
	}
	BLVR_LOG("Figure: %u thing(s) it carries kept out with it (tick %u)%s%s", parts.count, tick, parts.count != 0 ? ": " : "", text);
}

// What the hide rests on, read out of the game's objects: the figure's render
// node, and the viewport's key in that node's list. False where one of them
// is not there.
bool ReadHideState(void* figure, void* viewport, void*& node, UInt32& key, UInt32& count, bool& holds) {
	node = Field<void*>(figure, game::kActorRenderNode);
	if (node == nullptr || !Readable(node, game::kNodeHiddenForCount + sizeof(UInt32)) ||
	    !Readable(viewport, game::kViewportSpecifics + sizeof(void*))) {
		return false;
	}
	void* specifics = Field<void*>(viewport, game::kViewportSpecifics);
	if (specifics == nullptr || !Readable(specifics, game::kSpecificsKey + sizeof(UInt32))) {
		return false;
	}
	key = Field<UInt32>(specifics, game::kSpecificsKey);
	count = Field<UInt32>(node, game::kNodeHiddenForCount);
	const UInt32* keys = Field<const UInt32*>(node, game::kNodeHiddenFor);
	holds = count <= kListLimit && (count == 0 || Readable(keys, count * sizeof(UInt32))) && ListHolds(keys, count, key);
	return true;
}

// Once a session, two ticks after the first hide: whether the node's list
// holds the viewport's key - the hide is a command the renderer runs later.
void CheckHide(UInt32 tick) {
	if (g_checkAtTick == 0 || tick < g_checkAtTick || g_hidden.figure == nullptr) {
		return;
	}
	g_checkAtTick = 0;
	g_checked = true;
	void* node = nullptr;
	UInt32 key = 0, count = 0;
	bool holds = false;
	if (!ReadHideState(g_hidden.figure, g_hidden.viewport, node, key, count, holds)) {
		BLVR_LOG("Figure: its render node or the viewport's key is not there (tick %u) - it stays drawn", tick);
		return;
	}
	BLVR_LOG("Figure: its node %p is hidden for %u viewport(s), the player's (key %08X) %s (tick %u)", node, count, key,
	         holds ? "among them - it is not drawn in the eyes' pictures" : "NOT among them - it stays drawn", tick);
}

// The figure and what it carries out of the viewport's views; what it
// carried a tick ago and does not any more back in them.
void Hide(const FigureOrder& order, bool first, UInt32 tick) {
	g_hide(order.figure, order.viewport);
	// The weapon in the hand stays in the pictures where it is to be drawn
	// (vr/HandWeaponGame.h); taken into the hand it is shown again below, as
	// a thing no longer among the hidden.
	const UInt32 pawn = reinterpret_cast<UInt32>(order.figure);
	const FigureParts parts =
	    HandWeaponShown() ? Without(PartsOf(GameMemory{}, pawn), InHandParts(GameMemory{}, pawn)) : PartsOf(GameMemory{}, pawn);
	Each(parts, g_hide, order.viewport);
	Each(Dropped(g_parts, parts), g_show, order.viewport);
	if (first) {
		BLVR_LOG("Figure: kept out of the eyes' pictures from now on (tick %u) - %s at %p", tick, ClassOf(order.figure),
		         order.figure);
		if (!g_checked) {
			g_checkAtTick = tick + 2;
		}
	}
	if (first || !SameParts(parts, g_parts)) {
		NoteParts(parts, tick);
	}
	g_parts = parts;
}

// The figure back in the viewport's views, with what it carries now and
// what was hidden with it.
void Show(const FigureOrder& order, UInt32 tick) {
	g_show(order.figure, order.viewport);
	FigureParts parts = PartsOf(GameMemory{}, reinterpret_cast<UInt32>(order.figure));
	for (UInt32 i = 0; i < g_parts.count; ++i) {
		parts.Add(g_parts.actor[i]);
	}
	Each(parts, g_show, order.viewport);
	g_parts = {};
	BLVR_LOG("Figure: drawn again, with %u thing(s) it carries (tick %u)", parts.count, tick);
}

}  // namespace

void InstallFigureHide(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings) {
	g_image = image;
	InstallHandWeapon(image, sites, settings);
	InstallTrialKeys(settings);
	InstallFigureBones(image, sites, settings);
	InstallGogglesGesture(settings);
	InstallDirectWalk(sites, settings);
	InstallLeanCover(sites, settings);
	InstallPunch(sites, settings);
	g_hide = reinterpret_cast<ActorViewportFn>(sites.Get(game::Site::HideActorForViewport));
	g_show = reinterpret_cast<ActorViewportFn>(sites.Get(game::Site::ShowActorForViewport));
	if (g_hide == nullptr || g_show == nullptr) {
		g_hide = g_show = nullptr;
		BLVR_LOG("Figure: the game's hide-for-a-viewport functions are not found - the figure stays drawn in first person");
	}
}

// The weapon in the hand and what is on it out of the pictures while the
// drawn body's hand is empty (vr/HandWeapon.h, HandPartsHidden), and back
// in them after.
static FigureParts g_handHidden;

static void UpdateHandParts(bool hidden, void* figure, void* viewport, UInt32 tick) {
	const FigureParts now = hidden && figure != nullptr ? InHandParts(GameMemory{}, reinterpret_cast<UInt32>(figure)) : FigureParts{};
	if (SameParts(now, g_handHidden)) {
		return;
	}
	Each(Without(now, g_handHidden), g_hide, viewport);
	Each(Dropped(g_handHidden, now), g_show, viewport);
	BLVR_LOG(now.count != 0 ? "Weapon: the runtime gives no gun - the one in Sam's hand and what is on it (%u) are kept out of the pictures (tick %u)"
	                        : "Weapon: the one in Sam's hand and what is on it are in the pictures again (%u, tick %u)",
	         now.count != 0 ? now.count : g_handHidden.count, tick);
	g_handHidden = now;
}

void UpdateFigureHide(const Settings& settings, bool follows, void* viewActor, void* viewport, UInt32 tick) {
	const bool unwanted = FigureUnwanted(settings.firstPerson, FigureStays(settings.firstPersonFigure, settings.figureBody), follows);
	UpdateTrialKeys(settings);
	UpdateFigureBones(settings, FigureOf(viewActor), FigurePosed(settings.firstPerson, settings.figureBody, follows));
	UpdateFigureCrouch(FigureOf(viewActor), follows);
	UpdateGogglesGesture(settings, follows);
	UpdateDirectWalk(settings, follows, FigureOf(viewActor), viewport);
	UpdateLeanCover(settings, follows, FigureOf(viewActor), viewport);
	// The interface in pieces at the gun and the wrist, in first person.
	chasm::LinkHudPiece pieces[kMostHudPieces];
	UInt32 hudFlags = 0;
	const UInt32 hudCount = HudPiecesFor(settings.hudPieces, settings.firstPerson && follows, pieces, hudFlags);
	if (settings.hudPieces) {
		RuntimeHudPieces(hudFlags, pieces, hudCount);
	}
	if (g_hide == nullptr) {
		return;
	}
	UpdateHandWeapon(FigureOf(viewActor), tick);
	UpdateHandParts(HandPartsHidden(FigurePosed(settings.firstPerson, settings.figureBody, follows), HandWeaponAtGun(), HandWeaponShown()),
	                FigureOf(viewActor), viewport, tick);
	const FigureOrder order = PlanFigure(g_hidden, unwanted, FigureOf(viewActor), viewport);
	static FigureStep s_last = FigureStep::Nothing;
	if (order.step == FigureStep::Hide) {
		Hide(order, s_last != FigureStep::Hide, tick);
	} else if (order.step == FigureStep::Show) {
		Show(order, tick);
	} else if (s_last == FigureStep::Hide) {
		// Its things may be gone with it: not touched either.
		g_parts = {};
		BLVR_LOG("Figure: the view is no longer this figure's (tick %u) - left as it is", tick);
	}
	s_last = order.step;
	CheckHide(tick);
}

}  // namespace blvr::vr
