#pragma once

namespace blvr::vr {

// When a tick takes the settings a menu or an editor changed
// (core/SettingsApi.h). A tick decides things at its start, before the game's
// logic - whether the weapon in the hand is put at the runtime's gun
// (vr/HandWeapon.h) - and at its renders - whether the figure is drawn, where
// the view stands. Both go by the same settings only when a change is taken
// at the start. MEASURED before this (run win-chasm-weapon-hand of 22:26,
// 2026-12-02): taken at the renders, the switch back to third person drew the
// figure in a tick whose start had still put its weapon at the gun.
// Where no tick start comes - a build whose tap there is missing - the
// renders take the change, as they did.
class SettingsTurn {
public:
	// At the tick's start: taken here.
	bool AtStart() {
		startSeen_ = true;
		return true;
	}
	// At the tick's renders: taken only when no start came since the renders
	// before.
	bool AtRenders() {
		const bool take = !startSeen_;
		startSeen_ = false;
		return take;
	}

private:
	bool startSeen_ = false;
};

}  // namespace blvr::vr
