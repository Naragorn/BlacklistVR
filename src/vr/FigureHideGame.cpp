#include "vr/FigureHideGame.h"

#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "game/Rtti.h"
#include "vr/FigureHide.h"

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
UInt32 g_checkAtTick = 0;  // the tick in which the node's list is looked at; 0: no check due
bool g_checked = false;    // the hide was checked once this session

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
		s_figure = IsFigureClass(game::ClassNameOf(actor, g_image.base, g_image.end));
	}
	return s_figure ? actor : nullptr;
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

}  // namespace

void InstallFigureHide(const game::GameImage& image, const game::SiteTable& sites) {
	g_image = image;
	g_hide = reinterpret_cast<ActorViewportFn>(sites.Get(game::Site::HideActorForViewport));
	g_show = reinterpret_cast<ActorViewportFn>(sites.Get(game::Site::ShowActorForViewport));
	if (g_hide == nullptr || g_show == nullptr) {
		g_hide = g_show = nullptr;
		BLVR_LOG("Figure: the game's hide-for-a-viewport functions are not found - the figure stays drawn in first person");
	}
}

void UpdateFigureHide(bool unwanted, void* viewActor, void* viewport, UInt32 tick) {
	if (g_hide == nullptr) {
		return;
	}
	const FigureOrder order = PlanFigure(g_hidden, unwanted, FigureOf(viewActor), viewport);
	static FigureStep s_last = FigureStep::Nothing;
	if (order.step == FigureStep::Hide) {
		g_hide(order.figure, order.viewport);
		if (s_last != FigureStep::Hide) {
			BLVR_LOG("Figure: kept out of the eyes' pictures from now on (tick %u) - %s at %p", tick,
			         game::ClassNameOf(order.figure, g_image.base, g_image.end), order.figure);
			if (!g_checked) {
				g_checkAtTick = tick + 2;
			}
		}
	} else if (order.step == FigureStep::Show) {
		g_show(order.figure, order.viewport);
		BLVR_LOG("Figure: drawn again (tick %u)", tick);
	} else if (s_last == FigureStep::Hide) {
		BLVR_LOG("Figure: the view is no longer this figure's (tick %u) - left as it is", tick);
	}
	s_last = order.step;
	CheckHide(tick);
}

}  // namespace blvr::vr
