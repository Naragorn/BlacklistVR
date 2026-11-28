#pragma once

#include "game/Sites.h"

namespace blvr::probe {

// For the harness's stand-in gamepad (tools/mock-xinput), switched on with
// [Debug] StandInPad=1.
//
// The game asks XInput only for a pad it has found through DirectInput: for
// each of four pads it keeps a DirectInput device and a mark "this one is an
// XInput pad" (filled at 0x01AF24E0), and it keeps which pad it plays with
// (0x01AF10C0). Its input update asks XInput for that pad only when all
// three say so (0x01AF0E60, and the gate at game/Sites.h PadGate). No device
// stands behind the stand-in, so nothing says so.
//
// This says it for pad 0, every tick: a DirectInput device that is nothing
// (the game calls its device here and there, whatever the pad is), the mark,
// and the choice.
//
// It changes the game's own state and is no part of what a player runs.
void InstallPadGate(const game::SiteTable& sites);

}  // namespace blvr::probe
