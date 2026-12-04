#pragma once

#include "core/Types.h"
#include "game/EngineLayout.h"

namespace blvr::vr {

// The player's figure kept out of the eyes' pictures in first person.
//
// The view then stands inside the figure, and its head and helmet fill the
// picture (measured 2026-12-02, run win-fp). The game has its own way to
// leave an actor out of ONE viewport's views (game/Sites.h,
// HideActorForViewport): a list in the actor's render node of the viewports
// it is not drawn for. Nothing of the actor itself changes - its place, its
// collision, its animation, what the game's people see of it - and views
// into render targets, which have viewports of their own, keep it.
//
// Hidden every tick while it is wanted: the game shows the figure itself
// now and then (READ: its own first-person switch 0x00DA6B10 and three
// more callers of the show function), and a figure whose mesh is built
// anew starts with an empty list (DERIVED).

// Whether the figure is wanted out of the picture. `stays`: [VR]
// FirstPersonFigure. A shot the game directs shows the figure from outside.
inline bool FigureUnwanted(bool firstPerson, bool stays, bool cameraFollowsFigure) {
	return firstPerson && !stays && cameraFollowsFigure;
}

// Whether the figure stays in the picture in first person: asked to ([VR]
// FirstPersonFigure), or posed by the runtime's body ([VR] FigureBody).
inline bool FigureStays(bool firstPersonFigure, bool figureBody) { return firstPersonFigure || figureBody; }

// Whether the figure is posed by the runtime's body now (vr/FigureArms.h):
// in first person with [VR] FigureBody, while the camera follows it - a shot
// the game directs shows the game's own pose.
inline bool FigurePosed(bool firstPerson, bool figureBody, bool cameraFollowsFigure) {
	return firstPerson && figureBody && cameraFollowsFigure;
}

// Whether an actor of this class (its RTTI name) is a figure: a pawn. The
// view of a menu or of the start screen is rendered for the controller
// itself (MEASURED: `.?AVACharacterControl@@` at tick 0, `.?AVAEPlayerPawn@@`
// in the Paladin and in the mission; docs/engine.md).
inline bool IsFigureClass(const char* rttiName) {
	if (rttiName == nullptr) {
		return false;
	}
	for (const char* at = rttiName; *at != 0; ++at) {
		if (at[0] == 'P' && at[1] == 'a' && at[2] == 'w' && at[3] == 'n') {
			return true;
		}
	}
	return false;
}

// What is hidden now: the figure and the viewport it is hidden for.
struct FigureHidden {
	void* figure = nullptr;
	void* viewport = nullptr;
};

enum class FigureStep : UInt8 { Nothing, Hide, Show };

struct FigureOrder {
	FigureStep step = FigureStep::Nothing;
	void* figure = nullptr;
	void* viewport = nullptr;
};

// What to do in this tick. `figure`: the actor the player's view is rendered
// for where that is a figure, else null. Shown again only while it is still
// that actor and that viewport: one remembered from before a menu or a new
// level may be gone, and is not touched.
inline FigureOrder PlanFigure(FigureHidden& hidden, bool unwanted, void* figure, void* viewport) {
	if (unwanted && figure != nullptr && viewport != nullptr) {
		hidden = {figure, viewport};
		return {FigureStep::Hide, figure, viewport};
	}
	const FigureHidden was = hidden;
	hidden = {};
	if (!unwanted && was.figure != nullptr && was.figure == figure && was.viewport == viewport) {
		return {FigureStep::Show, figure, viewport};
	}
	return {};
}

// A count beyond this is no list's of the game that is read here.
constexpr UInt32 kListLimit = 64;

// --- What the figure carries -------------------------------------------
//
// The figure's weapons, what is on them, and the equipment it wears are
// actors of their own with render nodes of their own: with only the pawn
// hidden its rifle and its pistol float in the picture (MEASURED: run
// win-chasm-mission of 18:20, 2026-12-02; with them hidden too nothing of
// the figure is left in it, the run of 18:36). The game's own switch to a
// first-person actor (0x00DA6B10) hides the same set, found the same way
// (game/EngineLayout.h, kPawnInventory).

// The kinds of equipment whose actors the game takes there (its byte table
// at 0x00D9FDD0 / 0x01035830, the same sixteen in both executables).
constexpr bool EquipmentWorn(UInt32 kind) {
	constexpr UInt64 kWorn = (1ull << 2) | (1ull << 5) | (1ull << 8) | (1ull << 9) | (1ull << 10) | (1ull << 13) |
	                         (1ull << 14) | (1ull << 15) | (1ull << 0x17) | (1ull << 0x19) | (1ull << 0x21) |
	                         (1ull << 0x27) | (1ull << 0x29) | (1ull << 0x2E) | (1ull << 0x2F) | (1ull << 0x30);
	return kind < 64 && ((kWorn >> kind) & 1) != 0;
}

// A set of actors, by their addresses (the game is a 32-bit program).
constexpr UInt32 kPartLimit = 48;
struct FigureParts {
	UInt32 actor[kPartLimit] = {};
	UInt32 count = 0;

	bool Holds(UInt32 address) const {
		for (UInt32 i = 0; i < count; ++i) {
			if (actor[i] == address) {
				return true;
			}
		}
		return false;
	}
	void Add(UInt32 address) {
		if (address != 0 && count < kPartLimit && !Holds(address)) {
			actor[count++] = address;
		}
	}
};

// The entries of one of the game's arrays of pointers (its data at `at`,
// its count four bytes on) added to the set.
template <class Memory>
void AddListed(const Memory& memory, UInt32 at, FigureParts& parts) {
	UInt32 data = 0, count = 0;
	if (!memory.Word(at, data) || !memory.Word(at + 4, count) || data == 0 || count > kListLimit) {
		return;
	}
	for (UInt32 i = 0; i < count; ++i) {
		UInt32 entry = 0;
		if (memory.Word(data + 4 * i, entry)) {
			parts.Add(entry);
		}
	}
}

// What a pawn carries that is drawn with it. `Memory`: bool Word(address,
// UInt32& value) const - false where the address cannot be read. Nothing
// here says an entry IS an actor still; the caller looks at each.
template <class Memory>
FigureParts PartsOf(const Memory& memory, UInt32 pawn) {
	FigureParts parts;
	UInt32 inventory = 0;
	if (pawn == 0 || !memory.Word(pawn + game::kPawnInventory, inventory) || inventory == 0) {
		return parts;
	}
	for (UInt32 i = 0; i < game::kInventoryWeaponCount; ++i) {
		UInt32 weapon = 0;
		if (memory.Word(inventory + game::kInventoryWeapons + 4 * i, weapon) && weapon != 0) {
			parts.Add(weapon);
			AddListed(memory, weapon + game::kWeaponAttachments, parts);
		}
	}
	UInt32 items = 0, count = 0;
	if (!memory.Word(inventory + game::kInventoryItems, items) || !memory.Word(inventory + game::kInventoryItems + 4, count) ||
	    items == 0 || count > kListLimit) {
		return parts;
	}
	for (UInt32 i = 0; i < count; ++i) {
		UInt32 item = 0, kind = 0;
		if (memory.Word(items + 4 * i, item) && item != 0 && memory.Word(item + game::kItemKind, kind) &&
		    EquipmentWorn(kind & 0xFF)) {
			AddListed(memory, item + game::kItemActors, parts);
		}
	}
	return parts;
}

// What was carried and is not any more - a weapon laid down, say: it is to
// be shown again, or it would lie in the world unseen.
inline FigureParts Dropped(const FigureParts& before, const FigureParts& now) {
	FigureParts dropped;
	for (UInt32 i = 0; i < before.count; ++i) {
		if (!now.Holds(before.actor[i])) {
			dropped.Add(before.actor[i]);
		}
	}
	return dropped;
}

inline bool SameParts(const FigureParts& a, const FigureParts& b) {
	return a.count == b.count && Dropped(a, b).count == 0;
}

// A node's list of the viewports it is hidden for: whether it holds this
// viewport's key. For the log's check that a hide arrived
// (game/EngineLayout.h, kNodeHiddenFor).
inline bool ListHolds(const UInt32* keys, UInt32 count, UInt32 key) {
	if (keys == nullptr || count > kListLimit) {
		return false;
	}
	for (UInt32 i = 0; i < count; ++i) {
		if (keys[i] == key) {
			return true;
		}
	}
	return false;
}

}  // namespace blvr::vr
