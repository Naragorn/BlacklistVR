// The table of the game's sites is indexed by game::Site: each entry's name
// must be its own (a run of 2026-12-04 hooked the bones at the root-motion
// tap's address - three entries stood in another order than the enum).

#include <cstdio>
#include <cstring>

#include "game/Sites.h"

using namespace blvr;

int main() {
	struct Named {
		game::Site site;
		const char* name;
	};
	static const Named kNames[] = {
		{game::Site::GetEngine, "GetEngine"},
		{game::Site::SceneNodeFov, "SceneNodeFov"},
		{game::Site::SceneNodeFov2, "SceneNodeFov2"},
		{game::Site::SceneNodeFov2NearFar, "SceneNodeFov2NearFar"},
		{game::Site::SceneNodeFovNearFar, "SceneNodeFovNearFar"},
		{game::Site::RenderView, "RenderView"},
		{game::Site::PrepareViewIndexSet, "PrepareViewIndexSet"},
		{game::Site::ViewPoolReset, "ViewPoolReset"},
		{game::Site::RenderViewport, "RenderViewport"},
		{game::Site::SubmitView, "SubmitView"},
		{game::Site::ThreadingRead, "ThreadingRead"},
		{game::Site::RenderFrame, "RenderFrame"},
		{game::Site::FlipQueues, "FlipQueues"},
		{game::Site::AdvanceFrame, "AdvanceFrame"},
		{game::Site::MarkFlipped, "MarkFlipped"},
		{game::Site::RunCommands, "RunCommands"},
		{game::Site::InputUpdateKeys, "InputUpdateKeys"},
		{game::Site::GetActorCamera, "GetActorCamera"},
		{game::Site::SetRes, "SetRes"},
		{game::Site::ValidateResolution, "ValidateResolution"},
		{game::Site::Letterbox, "Letterbox"},
		{game::Site::InitialRenderer, "InitialRenderer"},
		{game::Site::ApplyOptions, "ApplyOptions"},
		{game::Site::SaveOptions, "SaveOptions"},
		{game::Site::HudViewport, "HudViewport"},
		{game::Site::CameraRotation, "CameraRotation"},
		{game::Site::MoveDirection, "MoveDirection"},
		{game::Site::CameraLook, "CameraLook"},
		{game::Site::JoyAxis, "JoyAxis"},
		{game::Site::CameraTick, "CameraTick"},
		{game::Site::AimTrace, "AimTrace"},
		{game::Site::WorldToViewport, "WorldToViewport"},
		{game::Site::ReticlePlace, "ReticlePlace"},
		{game::Site::CoveredScenes, "CoveredScenes"},
		{game::Site::PadGate, "PadGate"},
		{game::Site::HideActorForViewport, "HideActorForViewport"},
		{game::Site::ShowActorForViewport, "ShowActorForViewport"},
		{game::Site::AttachedRoot, "AttachedRoot"},
		{game::Site::ClipSize, "ClipSize"},
		{game::Site::RequestWeapon, "RequestWeapon"},
		{game::Site::AnimWorldPose, "AnimWorldPose"},
		{game::Site::RootVelocity, "RootVelocity"},
		{game::Site::CoverSearch, "CoverSearch"},
	};
	int failed = 0;
	if (sizeof(kNames) / sizeof(kNames[0]) != game::kSiteCount) {
		std::printf("  FAIL the list here has %u sites, the enum %u\n", static_cast<unsigned>(sizeof(kNames) / sizeof(kNames[0])),
		            static_cast<unsigned>(game::kSiteCount));
		++failed;
	}
	for (const Named& n : kNames) {
		const char* name = game::kSites[static_cast<UInt32>(n.site)].name;
		const bool ok = std::strcmp(name, n.name) == 0;
		if (!ok) {
			std::printf("  FAIL site %s: the table has %s there\n", n.name, name);
			++failed;
		}
	}
	std::printf(failed == 0 ? "all passed\n" : "%d failed\n", failed);
	return failed == 0 ? 0 : 1;
}
