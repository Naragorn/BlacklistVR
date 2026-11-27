#pragma once

#include "core/BranchDecode.h"
#include "core/Types.h"

namespace blvr::mem {

// What stands at a function entry BlacklistVR wants to detour, and what to do
// about it. Apart from installing the detour (core/Hook.cpp) so that every
// case runs in a test without a game process (tests/EntryPlanTest.cpp).
//
// Three cases:
//   - the game's own bytes: displace them into a trampoline, the usual detour;
//   - another plugin's relative jump (the Fusion Fix detours the same scene
//     constructors with safetyhook): chain. BlacklistVR's "original" becomes
//     that plugin's replacement, and the entry jumps to BlacklistVR first.
//     Nobody loses a hook, and the order of loading does not matter - a
//     plugin that comes later finds BlacklistVR's jump and does the same;
//   - anything else: another game version or a patch of another shape. Left
//     alone, and said so in the log.
enum class EntryState { Pristine, ForeignJump, Unknown };

struct EntryPlan {
	EntryState state = EntryState::Unknown;
	// ForeignJump only: where the jump that is already there leads.
	UInt32 foreignTarget = 0;
};

// current: the bytes at the entry now, at least max(expectedLength, 5) of
// them. expected: the game's own bytes for the instructions the detour
// displaces.
inline EntryPlan PlanEntry(const UInt8* current, UInt32 address, const UInt8* expected,
                           UInt32 expectedLength) {
	EntryPlan plan;
	bool pristine = true;
	for (UInt32 i = 0; i < expectedLength; ++i) {
		if (current[i] != expected[i]) {
			pristine = false;
			break;
		}
	}
	if (pristine) {
		plan.state = EntryState::Pristine;
		return plan;
	}
	RelativeBranch branch;
	if (DecodeRelativeBranch(current, address, branch) && branch.isJump) {
		plan.state = EntryState::ForeignJump;
		plan.foreignTarget = branch.target;
	}
	return plan;
}

}  // namespace blvr::mem
