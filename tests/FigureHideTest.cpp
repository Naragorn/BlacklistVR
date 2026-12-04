// Checks when the player's figure is kept out of the eyes' pictures and when
// it is shown again (vr/FigureHide.h).

#include <cstdio>
#include <initializer_list>
#include <map>

#include "game/EngineLayout.h"
#include "vr/FigureHide.h"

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

// The game's memory, as far as a test fills it: words by their address.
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
	// An array of pointers at `data`, and its data and count written at `at`.
	void List(UInt32 at, UInt32 data, std::initializer_list<UInt32> entries) {
		words[at] = data;
		words[at + 4] = static_cast<UInt32>(entries.size());
		UInt32 i = 0;
		for (UInt32 entry : entries) {
			words[data + 4 * i++] = entry;
		}
	}
};

bool Same(const FigureParts& parts, std::initializer_list<UInt32> actors) {
	if (parts.count != actors.size()) {
		return false;
	}
	UInt32 i = 0;
	for (UInt32 actor : actors) {
		if (parts.actor[i++] != actor) {
			return false;
		}
	}
	return true;
}

// A pawn at 0x1000 with an inventory at 0x2000: a rifle (0x3000, a sight
// and a silencer on it), no second weapon, a pistol (0x3800, nothing on
// it); a holster the figure wears (kind 2, one actor), a gadget it does
// not (kind 3), and goggles (kind 0x30, two actors, one of them gone).
FakeMemory AFigure() {
	FakeMemory memory;
	memory.words[0x1000 + game::kPawnInventory] = 0x2000;
	memory.words[0x2000 + game::kInventoryWeapons] = 0x3000;
	memory.words[0x2000 + game::kInventoryWeapons + 4] = 0;
	memory.words[0x2000 + game::kInventoryWeapons + 8] = 0x3800;
	memory.List(0x3000 + game::kWeaponAttachments, 0x4000, {0x4100, 0, 0x4200});
	memory.List(0x3800 + game::kWeaponAttachments, 0, {});
	memory.List(0x2000 + game::kInventoryItems, 0x5000, {0x5100, 0x5200, 0, 0x5300});
	memory.words[0x5100 + game::kItemKind] = 0xAABBCC02;  // the kind is the lowest byte
	memory.List(0x5100 + game::kItemActors, 0x6000, {0x6100});
	memory.words[0x5200 + game::kItemKind] = 3;
	memory.List(0x5200 + game::kItemActors, 0x6400, {0x6500});
	memory.words[0x5300 + game::kItemKind] = 0x30;
	memory.List(0x5300 + game::kItemActors, 0x6800, {0x6900, 0, 0x6A00});
	return memory;
}

bool Is(const FigureOrder& order, FigureStep step, void* figure, void* viewport) {
	return order.step == step && order.figure == figure && order.viewport == viewport;
}

}  // namespace

int main() {
	int a = 0, b = 0, v = 0, w = 0;
	void* sam = &a;
	void* other = &b;
	void* viewport = &v;
	void* second = &w;

	std::printf("Whether the figure is wanted out of the picture\n");
	Check(FigureUnwanted(true, false, true), "first person, its figure not to be drawn, the camera follows the figure: out");
	Check(!FigureUnwanted(false, false, true), "third person: it stays");
	Check(!FigureUnwanted(true, true, true), "first person with the figure asked to stay: it stays");
	Check(!FigureUnwanted(true, false, false), "a shot the game directs: it stays - the game's camera shows it from outside");

	std::printf("Whether the figure is posed by the runtime's body\n");
	Check(FigurePosed(true, true, true), "first person, [VR] FigureBody, the camera follows the figure: posed");
	Check(!FigurePosed(false, true, true), "third person: the game's own pose");
	Check(!FigurePosed(true, false, true), "without [VR] FigureBody: not");
	Check(!FigurePosed(true, true, false), "a shot the game directs: the game's own pose");
	Check(!FigureUnwanted(true, FigureStays(false, true), true), "a posed figure stays in the picture");
	Check(FigureStays(true, false) && !FigureStays(false, false), "and so does one asked to ([VR] FirstPersonFigure)");

	std::printf("Which actor is a figure\n");
	Check(IsFigureClass(".?AVAEPlayerPawn@@"), "the player's pawn");
	Check(IsFigureClass(".?AVAEPawn@@"), "any pawn");
	Check(!IsFigureClass(".?AVACharacterControl@@"), "the controller the menus' view is rendered for: not a figure");
	Check(!IsFigureClass(""), "no name");
	Check(!IsFigureClass(nullptr), "no class at all");
	Check(!IsFigureClass(".?AVAPaw@@"), "a name that only begins like it");

	std::printf("Hidden and shown again\n");
	FigureHidden hidden;
	Check(Is(PlanFigure(hidden, false, sam, viewport), FigureStep::Nothing, nullptr, nullptr), "nothing hidden, nothing wanted: nothing");
	Check(Is(PlanFigure(hidden, true, sam, viewport), FigureStep::Hide, sam, viewport), "wanted out: hidden for the player's viewport");
	Check(hidden.figure == sam && hidden.viewport == viewport, "and remembered");
	Check(Is(PlanFigure(hidden, true, sam, viewport), FigureStep::Hide, sam, viewport),
	      "every tick again: the game shows it itself now and then, and a new outfit starts shown");
	Check(Is(PlanFigure(hidden, false, sam, viewport), FigureStep::Show, sam, viewport), "no longer wanted out: shown again");
	Check(hidden.figure == nullptr && hidden.viewport == nullptr, "and forgotten");
	Check(Is(PlanFigure(hidden, false, sam, viewport), FigureStep::Nothing, nullptr, nullptr), "shown once, not every tick");

	std::printf("What is not known\n");
	Check(Is(PlanFigure(hidden, true, nullptr, viewport), FigureStep::Nothing, nullptr, nullptr), "no figure: nothing to hide");
	Check(Is(PlanFigure(hidden, true, sam, nullptr), FigureStep::Nothing, nullptr, nullptr), "no viewport: nothing to hide it for");
	PlanFigure(hidden, true, sam, viewport);
	Check(Is(PlanFigure(hidden, true, nullptr, viewport), FigureStep::Nothing, nullptr, nullptr) && hidden.figure == nullptr,
	      "hidden, then the view is no figure's any more (a menu, a new level): forgotten, not touched - it may be gone");
	PlanFigure(hidden, true, sam, viewport);
	Check(Is(PlanFigure(hidden, false, other, viewport), FigureStep::Nothing, nullptr, nullptr) && hidden.figure == nullptr,
	      "hidden, then another figure when it is to be shown: the old one not touched");
	PlanFigure(hidden, true, sam, viewport);
	Check(Is(PlanFigure(hidden, false, sam, second), FigureStep::Nothing, nullptr, nullptr),
	      "hidden, then another viewport when it is to be shown: not touched");
	PlanFigure(hidden, true, sam, viewport);
	Check(Is(PlanFigure(hidden, true, other, viewport), FigureStep::Hide, other, viewport) && hidden.figure == other,
	      "another figure while wanted out: that one hidden, the old one left as it is");

	std::printf("What the figure carries\n");
	Check(EquipmentWorn(2) && EquipmentWorn(5) && EquipmentWorn(0x17) && EquipmentWorn(0x30), "kinds the game takes");
	Check(!EquipmentWorn(0) && !EquipmentWorn(1) && !EquipmentWorn(3) && !EquipmentWorn(0x31) && !EquipmentWorn(0xFF),
	      "kinds it does not, and kinds beyond its table");
	{
		UInt32 taken = 0;
		for (UInt32 kind = 0; kind < 256; ++kind) {
			taken += EquipmentWorn(kind) ? 1 : 0;
		}
		Check(taken == 16, "sixteen kinds in all, as the game's table has");
	}
	FakeMemory memory = AFigure();
	Check(Same(PartsOf(memory, 0x1000), {0x3000, 0x4100, 0x4200, 0x3800, 0x6100, 0x6900, 0x6A00}),
	      "the weapons with what is on them, then the actors of the equipment worn - nulls and other kinds left out");
	Check(PartsOf(memory, 0).count == 0, "no pawn: nothing");
	Check(PartsOf(memory, 0x9000).count == 0, "a pawn that cannot be read: nothing");
	memory.words[0x1000 + game::kPawnInventory] = 0;
	Check(PartsOf(memory, 0x1000).count == 0, "no inventory: nothing");
	memory = AFigure();
	memory.words[0x3000 + game::kWeaponAttachments + 4] = kListLimit + 1;
	Check(Same(PartsOf(memory, 0x1000), {0x3000, 0x3800, 0x6100, 0x6900, 0x6A00}),
	      "a count no such list has: that list not believed, the rest taken");
	memory = AFigure();
	memory.words[0x2000 + game::kInventoryItems + 4] = 0x80000000;
	Check(Same(PartsOf(memory, 0x1000), {0x3000, 0x4100, 0x4200, 0x3800}), "the same for the equipment's list");
	memory = AFigure();
	memory.words.erase(0x4000 + 8);
	Check(Same(PartsOf(memory, 0x1000), {0x3000, 0x4100, 0x3800, 0x6100, 0x6900, 0x6A00}), "an entry that cannot be read: left out");
	memory = AFigure();
	memory.words.erase(0x5300 + game::kItemKind);
	Check(Same(PartsOf(memory, 0x1000), {0x3000, 0x4100, 0x4200, 0x3800, 0x6100}), "an item whose kind cannot be read: left out");
	memory = AFigure();
	memory.words[0x2000 + game::kInventoryWeapons + 4] = 0x3000;
	Check(Same(PartsOf(memory, 0x1000), {0x3000, 0x4100, 0x4200, 0x3800, 0x6100, 0x6900, 0x6A00}), "an actor listed twice: taken once");
	{
		FigureParts full;
		for (UInt32 i = 0; i < kPartLimit + 5; ++i) {
			full.Add(0x100 + i);
		}
		full.Add(0);
		Check(full.count == kPartLimit && full.Holds(0x100) && !full.Holds(0x100 + kPartLimit) && !full.Holds(0),
		      "no more parts than there is room for, and never null");
	}

	std::printf("What the figure carries no longer\n");
	{
		FigureParts before, now;
		for (UInt32 actor : {0x10u, 0x20u, 0x30u}) {
			before.Add(actor);
		}
		for (UInt32 actor : {0x30u, 0x40u, 0x10u}) {
			now.Add(actor);
		}
		Check(Same(Dropped(before, now), {0x20}), "what was carried and is not any more: to be shown again");
		Check(Dropped(before, before).count == 0, "nothing dropped: nothing");
		Check(Same(Dropped(before, FigureParts{}), {0x10, 0x20, 0x30}), "nothing carried any more: all of it");
		Check(Dropped(FigureParts{}, now).count == 0, "nothing carried before: nothing");
		Check(SameParts(before, before) && !SameParts(before, now) && !SameParts(before, FigureParts{}), "whether two sets are the same");
	}

	std::printf("What the node's list says\n");
	UInt32 key = 0x1234;
	UInt32 keys[3] = {0x1111, 0x1234, 0x2222};
	Check(ListHolds(keys, 3, key), "the viewport's key among the node's: hidden for it");
	Check(!ListHolds(keys, 1, key), "not among the first one");
	Check(!ListHolds(keys, 0, key) && !ListHolds(nullptr, 3, key), "an empty list, no list");
	Check(!ListHolds(keys, kListLimit + 1, key), "a count no list of viewports has: not believed");

	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
