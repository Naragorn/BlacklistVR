#pragma once

#include "core/Settings.h"
#include "game/GameImage.h"
#include "game/Sites.h"

namespace blvr::vr {

// The size and shape of the game's frame while VR runs: the frame made for
// the headset (vr/EyeFrame.h), in a window, with the world drawn into all of
// it. The game decides that in several places, and each is told:
//   - its video options, where a block of them is applied (at the renderer's
//     start and at every change): the headset's frame is put into the block,
//     so the game itself holds a window of that size as its choice
//     (vr/FrameOptions.h has why forcing it further down is not enough);
//   - the settings writer: the player's own choice goes to disk;
//   - the check of a requested size, which for a window may put a size
//     derived from the desktop in its place: the size asked for is put back;
//   - SetRes, for the requests that do not come from the options;
//   - the letterbox, which keeps the world in a 16:9 part of a frame of any
//     other shape: the whole frame - with or without [VR] EyeSizedFrame, for
//     an eye's rectangle (vr/EyeProjection.h) is a part of the whole frame.
//
// ensureRuntime: starts the VR runtime, once, and says whether VR runs. The
// renderer's start is on the game's own thread before the device exists,
// which is the place to start it.
void InstallFrameHooks(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings,
                       bool (*ensureRuntime)());

// The game's antialiasing as the last block of video options was applied
// with (the session's own, or the player's where the session holds none);
// -1 before any block was applied.
SInt32 AppliedAntialiasing();

}  // namespace blvr::vr
