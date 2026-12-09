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
	// What came to nothing, for the next look at why: forty lines a run.
	GogglesMiss miss;
	static UInt32 s_said = 0;
	if (g_gesture.TakeMiss(miss) && s_said < 40) {
		++s_said;
		if (miss.note == GogglesNote::NoPull) {
			BLVR_LOG("Goggles: the off hand was held before the eyes and left without a pull - down %.2f m at most, %.2f asked; last %.2f m ahead, "
			         "%.2f to the right, %.2f up",
			         miss.down, kGogglesPullMetres, miss.hand.ahead, miss.hand.side, miss.hand.up);
		} else {
			BLVR_LOG("Goggles: the off hand stays near the eyes, not in the gesture's place - %.2f m ahead (%.2f to %.2f), %.2f to the right "
			         "(within %.2f), %.2f up (%.2f to %.2f)",
			         miss.hand.ahead, kGogglesAheadMin, kGogglesAheadMax, miss.hand.side, kGogglesSideMax, miss.hand.up, kGogglesUpMin,
			         kGogglesUpMax);
		}
	}
}

bool GogglesPressing() { return g_pressing; }

}  // namespace blvr::vr
