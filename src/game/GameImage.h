#pragma once

#include "core/Types.h"
#include "game/Sites.h"

namespace blvr::game {

// The game executable this process runs, as far as BlacklistVR needs it.
struct GameImage {
	UInt32 base = 0;       // where the executable is loaded
	UInt32 end = 0;        // the first address past it
	UInt32 codeBase = 0;   // its .text section in memory
	UInt32 codeSize = 0;
	bool directX11 = false;  // Blacklist_DX11_game.exe (it imports d3d11.dll)
	char fileName[64] = "";
};

// Reads the running executable's headers. False when it has no .text section.
bool ReadGameImage(GameImage& out);

// Finds every site of game/Sites.h in the image and writes one log line for
// each. Returns the number of sites that were not found.
UInt32 ResolveSites(const GameImage& image, SiteTable& out);

}  // namespace blvr::game
