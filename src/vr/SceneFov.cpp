#include "vr/SceneFov.h"

#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "game/EngineLayout.h"
#include "vr/StereoPlan.h"

namespace blvr::vr {
namespace {

using game::Field;
using game::Rotator;
using game::Vector;

// thiscall, the node in ecx; the replacement is fastcall with edx unused.
using SceneNodeFn = void*(__thiscall*)(void*, void*, void*, const Vector*, const Rotator*, float, float, float, float);
SceneNodeFn g_sceneNode = nullptr;
EyeSceneState g_eye;
bool g_behindEntry = false;

bool EyesScene(void* viewport, float fov) {
	return g_eye.active && viewport == g_eye.viewport && fov > 0.0f && GetCurrentThreadId() == g_eye.thread;
}

// The eye's field of view put into the constructor's arguments; the second
// field of view keeps its ratio to the first.
void EyeFieldOfView(float& fov, float& fov2, float nearPlane, float& farPlane) {
	fov2 *= g_eye.degrees / fov;
	if (g_eye.nearOnly) {
		farPlane = FlushFarPlane(nearPlane);
	}
	fov = g_eye.degrees;
}

// The arguments are set behind the constructor's first five bytes, where its
// frame stands (push ebp; mov ebp, esp; push -1 - game/Sites.h): the Fusion
// Fix hooks the constructor's entry and reworks the field of view it is
// handed for the frame's shape, and a plugin's hook at an entry returns to
// the bytes behind what it displaced. So this runs after it and has the last
// word. MEASURED the other way round: the eye's field of view, set in front
// of the Fusion Fix's hook, came out narrower and the world too large in the
// eye (run win-fusionfix-hub of 19:39).
void __cdecl SceneNodeArgumentsTap(mem::TapContext* context) {
	struct Arguments {
		void* viewport;
		void* actor;
		const Vector* origin;
		const Rotator* rotation;
		float fov, fov2, nearPlane, farPlane;
	};
	auto* arguments = reinterpret_cast<Arguments*>(context->ebp + 8);
	if (EyesScene(arguments->viewport, arguments->fov)) {
		EyeFieldOfView(arguments->fov, arguments->fov2, arguments->nearPlane, arguments->farPlane);
	}
}

void* __fastcall SceneNodeHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                               const Rotator* rotation, float fov, float fov2, float nearPlane, float farPlane) {
	if (!EyesScene(viewport, fov)) {
		return g_sceneNode(node, viewport, actor, origin, rotation, fov, fov2, nearPlane, farPlane);
	}
	if (!g_behindEntry) {
		EyeFieldOfView(fov, fov2, nearPlane, farPlane);  // the tap is missing: here, in front of whoever else is at the entry
	}
	void* built = g_sceneNode(node, viewport, actor, origin, rotation, fov, fov2, nearPlane, farPlane);
	// The engine derives the height of the frustum from the frame's shape and
	// this pixel aspect; the next frame's frustum is fitted with it.
	const float pixelAspect = Field<float>(node, game::kSceneNodePixelAspect);
	static bool s_noted = false;
	if (pixelAspect > 0.01f && (pixelAspect != g_eye.pixelAspect || !s_noted)) {
		s_noted = true;
		BLVR_LOG("VR: the eye camera's pixel aspect is %.4f (was taken as %.4f) - its frame is %dx%d", pixelAspect,
		         g_eye.pixelAspect, Field<SInt32>(node, game::kSceneNodeSizeX), Field<SInt32>(node, game::kSceneNodeSizeY));
		g_eye.pixelAspect = pixelAspect;
	}
	return built;
}

}  // namespace

EyeSceneState& EyeScene() { return g_eye; }

bool InstallSceneFov(const game::SiteTable& sites) {
	const UInt32 entry = sites.Get(game::Site::SceneNodeFov2NearFar);
	if (!mem::InstallEntryDetour("SceneNodeFov2NearFar (VR)", entry, game::kSceneNodeEntry, game::kSceneNodeEntryLength,
	                             reinterpret_cast<void*>(&SceneNodeHook), reinterpret_cast<void**>(&g_sceneNode))) {
		return false;
	}
	// What stands behind the entry's five bytes is "push <address>".
	const UInt32 behindEntry = entry + game::kSceneNodeEntryLength;
	UInt8 pushed[5];
	std::memcpy(pushed, reinterpret_cast<const void*>(behindEntry), sizeof(pushed));
	pushed[0] = 0x68;
	g_behindEntry = mem::InstallTap("SceneNodeFov2NearFar arguments", behindEntry, pushed, sizeof(pushed), &SceneNodeArgumentsTap);
	if (!g_behindEntry) {
		BLVR_LOG("VR: the eye's field of view is set at the constructor's entry - a plugin that changes it there has the "
		         "last word");
	}
	return true;
}

}  // namespace blvr::vr
