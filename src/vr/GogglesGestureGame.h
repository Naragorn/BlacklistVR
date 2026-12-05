#pragma once

#include "core/Settings.h"

namespace blvr::vr {

// The game's side of vr/GogglesGesture.h: the runtime's head and off hand
// (its body's joints), whether that hand holds a gun, and the goggles'
// button pressed. Without [VR] GogglesGesture nothing here is read.

void InstallGogglesGesture(const Settings& settings);

// Each tick, on the game's thread.
void UpdateGogglesGesture(const Settings& settings, bool follows);

// Whether the goggles' button is to be down now (vr/HandInputGame.cpp adds it
// to the pad's keys).
bool GogglesPressing();

}  // namespace blvr::vr
