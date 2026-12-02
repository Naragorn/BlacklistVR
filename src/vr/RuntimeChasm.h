#pragma once

#include "vr/Runtime.h"

namespace blvr::vr::chasm {

// The Chasms VR Framework's runtime (RustVR) in the place of OpenVR's, behind
// vr/Runtime.h's functions: blvr_chasm.dll beside the plugin connects to it
// (vr/ChasmLink.h), vr/ChasmSpace.h has the arithmetic.
//
// The runtime is a program of its own (rustvr-play.exe) that owns the headset
// through OpenXR and draws the player's body and hands over the game's
// pictures. It has to run before the game starts.

// Loads the library, finds the runtime and waits for a frame that describes
// the headset. False - and the log says why - when there is no library, no
// runtime, or no tracked headset within the wait.
bool Start(HeadsetInfo& headset);

// The runtime's next frame's head pose; false when it gives none.
bool WaitHead(openvr::HmdMatrix34& head);

// The newest head pose, without waiting.
bool HeadNow(openvr::HmdMatrix34& head);

// One eye's picture for the slot that Finish publishes. Without a pose: the
// head's that WaitHead last gave.
void NoteEye(int eye, void* texture, const EyeBounds& bounds, const openvr::HmdMatrix34* renderedWith);

// Writes the game's state; and where both eyes have a picture, copies them
// into the runtime's textures and publishes them.
void Finish(const FrameReport& report, const HeadsetInfo& headset);

// Whether the runtime's recenter count changed since this was last asked.
bool TakeRecenter();

}  // namespace blvr::vr::chasm
