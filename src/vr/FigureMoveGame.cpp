#include "vr/FigureMoveGame.h"

#include <windows.h>

#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "game/Rtti.h"

namespace blvr::vr {
namespace {

game::GameImage g_image;

// A word of the game's memory; a pointer found there may be stale.
bool Word(UInt32 address, UInt32& value) {
	const void* at = reinterpret_cast<const void*>(address);
	if (address == 0 || !mem::Readable(at, sizeof(UInt32))) {
		return false;
	}
	value = *static_cast<const UInt32*>(at);
	return true;
}

// The class of machine `layer`'s current state, null where there is none.
const char* StateClass(UInt32 pawn, UInt32 layer) {
	UInt32 machine = 0, flags = 0, state = 0;
	if (!Word(pawn + game::kPawnStateMachines + 4 * layer, machine) || !Word(machine + game::kMachineFlags, flags) ||
	    (flags & game::kMachineStateValid) == 0 || !Word(machine + game::kMachineState, state) || state == 0 ||
	    !mem::Readable(reinterpret_cast<const void*>(state), sizeof(UInt32))) {
		return nullptr;
	}
	return game::ClassNameOf(reinterpret_cast<const void*>(state), g_image.base, g_image.end);
}

const char* g_said[game::kPawnStateMachineCount] = {};
UInt32 g_lines = 0;

}  // namespace

void InstallFigureMove(const game::GameImage& image) { g_image = image; }

Move FigureMoveNow(void* figure) {
	if (figure == nullptr || g_image.base == 0) {
		return Move::None;
	}
	const UInt32 pawn = reinterpret_cast<UInt32>(figure);
	Move first = Move::None;
	for (UInt32 layer = 0; layer < game::kPawnStateMachineCount; ++layer) {
		const char* name = StateClass(pawn, layer);
		const Move move = MoveOfClass(name);
		if (layer == 0) {
			first = move;
		}
		// The class names are the executable's own strings: one pointer a class.
		if (name != g_said[layer] && g_lines < 2000) {
			g_said[layer] = name;
			++g_lines;
			BLVR_LOG("Figure: state machine %u is in %s (%s), %lu ms", layer, name != nullptr ? name : "no state", MoveWord(move),
			         static_cast<unsigned long>(GetTickCount()));
		}
	}
	return first;
}

}  // namespace blvr::vr
