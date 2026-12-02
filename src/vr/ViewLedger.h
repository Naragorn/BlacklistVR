#pragma once

#include "vr/Runtime.h"

namespace blvr::vr {

// Where each eye's view stood in the game's world, kept from the view's
// submission to the picture it becomes - a picture is of the view submitted
// one render before it is presented (vr/StereoPlan.h), and with one eye a
// tick an eye's picture is older than the newest view. A runtime that draws
// things of its own into the pictures (the framework's body and hands) is
// told each picture's own mapping (Runtime.h, FinishSubmit).
struct ViewLedger {
	ViewMapping submitted[2];  // what each eye's view was last submitted with
	ViewMapping pictured[2];   // what each eye's picture was drawn with
	ViewMapping newest;        // the last view submitted, either eye's

	// An eye's view goes to the renderer. A mapping not known (the view is
	// the game's own, [Debug] EyeCamera=0) is noted as that.
	void Submitted(int eye, const ViewMapping& mapping) {
		if (eye < 0 || eye > 1) {
			return;
		}
		submitted[eye] = mapping;
		newest = mapping;
	}

	// The eye's picture was taken: it is of the view last submitted for it.
	void Pictured(int eye) {
		if (eye >= 0 && eye <= 1) {
			pictured[eye] = submitted[eye];
		}
	}

	// What is said with the pictures handed over now. `world`: they are views
	// of the world (not a menu, a film or a loading screen shown flat).
	// `follows`: the game's camera follows the player's figure - otherwise it
	// is a shot the game directs. `ownBody`: the runtime's body and hands
	// stand in for the figure ([VR] FirstPerson).
	FrameReport Report(bool world, bool follows, bool covered, bool ownBody, float unitsPerMetre, const Pose& head) const {
		FrameReport report;
		report.world = world;
		report.directed = !follows;
		report.covered = covered;
		report.rig = ownBody;
		report.unitsPerMetre = unitsPerMetre;
		report.eye[0] = pictured[0];
		report.eye[1] = pictured[1];
		report.now = newest;
		report.head = head;
		return report;
	}
};

}  // namespace blvr::vr
