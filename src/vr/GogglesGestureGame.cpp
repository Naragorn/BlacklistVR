#include "vr/GogglesGestureGame.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "vr/ChasmSpace.h"
#include "vr/GogglesGesture.h"
#include "vr/Runtime.h"

namespace blvr::vr {
namespace {

GogglesGesture g_gesture;
bool g_pressing = false;

// Whether the off (left) hand holds one of the runtime's guns: its foregrip
// on the long gun, or a gun in that hand.
bool OffHandHolds() {
	chasm::LinkGun gun;
	const UInt32 kinds[] = {chasm::kGunPistol, chasm::kGunRifle};
	for (const UInt32 kind : kinds) {
		if (RuntimeGun(kind, gun) && (gun.flags & chasm::kGunHeldLeft) != 0) {
			return true;
		}
	}
	return false;
}

}  // namespace

void InstallGogglesGesture(const Settings& settings) {
	if (settings.gogglesGesture) {
		BLVR_LOG("Goggles: [VR] GogglesGesture - the off hand held before the eyes and pulled down switches the goggles");
	}
}

void UpdateGogglesGesture(const Settings& settings, bool follows) {
	if (!settings.gogglesGesture) {
		g_pressing = false;
		return;
	}
	GogglesInput in;
	in.nowMs = GetTickCount();
	chasm::LinkBody body;
	if (follows && RuntimeBody(body) && body.joints[chasm::joint::kHead].valid != 0 && body.joints[chasm::joint::kLeftHand].valid != 0) {
		in.known = true;
		in.hand = HandFromEyesOf(chasm::FromLink(body.joints[chasm::joint::kHead]),
		                         chasm::FromLink(body.joints[chasm::joint::kLeftHand]).position, body.scale);
		in.handFree = !OffHandHolds();
	}
	const bool pressing = g_gesture.Step(in);
	if (pressing && !g_pressing) {
		BLVR_LOG("Goggles: the off hand pulled down before the eyes (%.2f m ahead, %.2f up) - the goggles' button is pressed", in.hand.ahead,
		         in.hand.up);
	}
	g_pressing = pressing;
}

bool GogglesPressing() { return g_pressing; }

}  // namespace blvr::vr
