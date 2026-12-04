#include "vr/FigureBonesGame.h"

#include <cstdlib>
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "vr/FigureBones.h"

namespace blvr::vr {
namespace {

using game::Field;
using mem::Readable;

// thiscall on an animation model, ret 8 (game/Sites.h, AnimWorldPose). What
// it gives back is not read; it is handed on as it came.
using WorldPoseFn = int(__thiscall*)(void* model, float seconds, UInt32* mask);

// The most bones a model has (READ: the bitset of its bones, 0x01CE04A0, is
// seven words).
constexpr UInt32 kMostBones = 224;

WorldPoseFn g_original = nullptr;
char g_wanted[32] = "";
float g_scale = 0.0f;
float g_from = 0.0f;
float g_until = 0.0f;

// The model whose bones are changed and which of them, written on the game's
// thread, read under the lock wherever the game works the bones out.
SRWLOCK g_lock = SRWLOCK_INIT;
void* volatile g_model = nullptr;
bool g_acts = false;
bool g_under[kMostBones] = {};
UInt32 g_count = 0;

// Counted where the bones are worked out, taken by the game's thread.
volatile LONG g_calls = 0;      // for the figure's model
volatile LONG g_puts = 0;       // the scale written
volatile LONG g_putsHere = 0;   // of them on the game's thread
volatile DWORD g_gameThread = 0;

void Put(void* model) {
	UInt8* bones = Field<UInt8*>(model, game::kModelWorldBones);
	if (bones == nullptr) {
		return;
	}
	for (UInt32 i = 0; i < g_count; ++i) {
		if (g_under[i]) {
			float* scale = reinterpret_cast<float*>(bones + i * game::kWorldBoneSize + game::kWorldBoneScale);
			scale[0] = scale[1] = scale[2] = g_scale;
		}
	}
	InterlockedIncrement(&g_puts);
	if (GetCurrentThreadId() == g_gameThread) {
		InterlockedIncrement(&g_putsHere);
	}
}

int __fastcall WorldPoseHook(void* model, void* /*edx*/, float seconds, UInt32* mask) {
	const int result = g_original(model, seconds, mask);
	if (model == nullptr || model != g_model) {
		return result;
	}
	InterlockedIncrement(&g_calls);
	AcquireSRWLockShared(&g_lock);
	if (model == g_model && g_acts && (Field<UInt8>(model, game::kModelFlags) & game::kModelWorldDone) != 0) {
		Put(model);
	}
	ReleaseSRWLockShared(&g_lock);
	return result;
}

// The figure's animation model, or null.
void* ModelOf(void* figure) {
	if (figure == nullptr || !Readable(figure, game::kActorAnim + sizeof(void*))) {
		return nullptr;
	}
	void* anim = Field<void*>(figure, game::kActorAnim);
	if (anim == nullptr || !Readable(anim, game::kAnimModel + sizeof(void*))) {
		return nullptr;
	}
	void* model = Field<void*>(anim, game::kAnimModel);
	return model != nullptr && Readable(model, game::kModelWorldBones + sizeof(void*)) ? model : nullptr;
}

struct Skeleton {
	UInt32 count = 0;
	char names[kMostBones][game::kBoneNameLength] = {};
	const char* named[kMostBones] = {};
	SInt16 parents[kMostBones] = {};
	int commonHead = -1;
};

// The model's skeleton as the plugin reads it; false where it cannot be read.
bool ReadSkeleton(void* model, Skeleton& out) {
	void* skeleton = Field<void*>(model, game::kModelSkeleton);
	if (skeleton == nullptr || !Readable(skeleton, game::kSkeletonCommonBones + sizeof(void*))) {
		return false;
	}
	out.count = Field<UInt8>(skeleton, game::kSkeletonBoneCount);
	void** bones = Field<void**>(skeleton, game::kSkeletonBones);
	if (out.count == 0 || bones == nullptr || !Readable(bones, out.count * sizeof(void*))) {
		return false;
	}
	for (UInt32 i = 0; i < out.count; ++i) {
		void* bone = bones[i];
		out.parents[i] = -1;
		out.named[i] = nullptr;
		if (bone == nullptr || !Readable(bone, game::kBoneParent + sizeof(SInt16))) {
			continue;
		}
		std::memcpy(out.names[i], static_cast<const char*>(bone) + game::kBoneName, game::kBoneNameLength - 1);
		out.names[i][game::kBoneNameLength - 1] = '\0';
		out.named[i] = out.names[i];
		out.parents[i] = Field<SInt16>(bone, game::kBoneParent);
	}
	const SInt16* common = Field<const SInt16*>(skeleton, game::kSkeletonCommonBones);
	if (common != nullptr && Readable(common, (game::kCommonBoneHead + 1) * sizeof(SInt16))) {
		out.commonHead = common[game::kCommonBoneHead];
	}
	return true;
}

void SaySkeleton(void* model, const Skeleton& s) {
	BLVR_LOG("Bones: the figure's model %p has a skeleton of %u bones (the model's own count: %u); the game's head (its bones of "
	         "common use, slot 12) is bone %d",
	         model, s.count, Field<UInt32>(model, game::kModelBoneCount), s.commonHead);
	for (UInt32 i = 0; i < s.count; ++i) {
		BLVR_LOG("Bones:   %3u %-32s parent %d", i, s.named[i] != nullptr ? s.named[i] : "(not read)", s.parents[i]);
	}
}

// The bone the setting names: a bone's name, or "@n" for slot n of the
// game's bones of common use (only the head's slot, 12, is read).
int ProbedBone(const Skeleton& s) {
	if (g_wanted[0] == '@') {
		return std::atoi(g_wanted + 1) == static_cast<int>(game::kCommonBoneHead) ? s.commonHead : -1;
	}
	return BoneNamed(s.named, s.count, g_wanted);
}

// A new model for the figure: its skeleton read, the bones to change marked.
void TakeModel(void* model) {
	static Skeleton s_skeleton;
	Skeleton& s = s_skeleton;
	const bool read = model != nullptr && ReadSkeleton(model, s);
	const int probed = read ? ProbedBone(s) : -1;
	AcquireSRWLockExclusive(&g_lock);
	g_count = read && s.count <= kMostBones ? s.count : 0;
	const UInt32 marked = SubtreeOf(s.parents, g_count, probed, g_under);
	g_model = marked != 0 ? model : nullptr;
	ReleaseSRWLockExclusive(&g_lock);
	if (model == nullptr) {
		return;
	}
	if (!read) {
		BLVR_LOG("Bones: the figure's model %p has no skeleton to read - nothing is changed", model);
		return;
	}
	SaySkeleton(model, s);
	BLVR_LOG("Bones: the probe's bone \"%s\" is %d (%s) - with it %u bone(s) get the scale %.3f in the world", g_wanted, probed,
	         probed >= 0 ? s.names[probed] : "none", marked, g_scale);
}

}  // namespace

void InstallFigureBones(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings) {
	(void)image;
	if (settings.boneProbe[0] == '\0') {
		return;
	}
	if (!mem::InstallEntryDetour("AnimWorldPose", sites.Get(game::Site::AnimWorldPose), game::kAnimWorldPoseEntry,
	                             sizeof(game::kAnimWorldPoseEntry), reinterpret_cast<void*>(&WorldPoseHook),
	                             reinterpret_cast<void**>(&g_original))) {
		g_original = nullptr;
		BLVR_LOG("Bones: the function that works a model's bones out is not hooked - the probe does nothing");
		return;
	}
	strncpy_s(g_wanted, settings.boneProbe, _TRUNCATE);
	g_scale = settings.boneProbeScale;
	g_from = settings.boneProbeFrom;
	g_until = settings.boneProbeUntil;
	BLVR_LOG("Bones: the probe is set - bone \"%s\" and those under it get the scale %.3f from second %.0f%s%.0f", g_wanted, g_scale,
	         g_from, g_until > 0.0f ? " to " : "", g_until);
}

void UpdateFigureBones(void* figure) {
	if (g_original == nullptr) {
		return;
	}
	g_gameThread = GetCurrentThreadId();
	void* model = ModelOf(figure);
	static void* s_model = nullptr;
	if (model != s_model) {
		s_model = model;
		TakeModel(model);
	}
	const double now = log::Seconds();
	const bool acts = ProbeActs(static_cast<float>(now), g_from, g_until);
	AcquireSRWLockExclusive(&g_lock);
	const bool changed = acts != g_acts;
	g_acts = acts;
	ReleaseSRWLockExclusive(&g_lock);
	if (changed) {
		BLVR_LOG("Bones: the probe %s", acts ? "acts from now on" : "acts no longer");
	}
	static double s_said = 0.0;
	if (now - s_said >= 5.0) {
		s_said = now;
		const LONG calls = InterlockedExchange(&g_calls, 0);
		const LONG puts = InterlockedExchange(&g_puts, 0);
		const LONG here = InterlockedExchange(&g_putsHere, 0);
		BLVR_LOG("Bones: in 5 s the figure's bones were worked out %ld time(s); the scale was written %ld time(s), %ld on the game's "
		         "thread",
		         calls, puts, here);
	}
}

}  // namespace blvr::vr
