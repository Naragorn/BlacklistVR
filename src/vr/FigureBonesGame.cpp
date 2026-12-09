#include "vr/FigureBonesGame.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "vr/ChasmSpace.h"
#include "vr/DirectWalk.h"
#include "vr/FigureArms.h"
#include "vr/FigureBones.h"
#include "vr/FigureCrouch.h"
#include "vr/FigureHands.h"
#include "vr/FigureMoveGame.h"
#include "vr/FigureNear.h"
#include "vr/GazeHooks.h"
#include "vr/Runtime.h"
#include "vr/TrialKeysGame.h"
#include "vr/ViewBase.h"

namespace blvr::vr {
namespace {

using game::Field;
using mem::Readable;

// thiscall on an animation model, ret 8 (game/Sites.h, AnimWorldPose). What
// it gives back is not read; it is handed on as it came.
using WorldPoseFn = int(__thiscall*)(void* model, float seconds, UInt32* mask);

WorldPoseFn g_original = nullptr;
char g_wanted[32] = "";  // [Debug] BoneProbe
float g_scale = 0.0f;
float g_from = 0.0f;
float g_until = 0.0f;
bool g_body = false;  // [VR] FigureBody
bool g_torsoOn = true;  // [VR] FigureTorso
bool g_nearLog = false;  // [Debug] NearLog
bool g_duckLowersView = true;  // [VR] DuckLowersView
bool g_ownTakedown = false;  // [VR] TakedownOwnBody
float g_unitsPerMetre = 100.0f;

// One of the figure's arms: its bones, and the runtime's arm to pose it to.
struct Arm {
	ArmBones bones;
	ArmMasks masks;
	bool known = false;   // its bones were found
	ArmTarget target;
	bool aimed = false;   // the runtime's arm is known this tick
	int fingers[4][3] = {{-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}};  // index .. little, knuckle first
	float curl[5] = {};   // the runtime's, thumb .. little
	bool curled = false;  // the runtime gave them this tick
};

// The model whose bones are changed and how, written on the game's thread,
// read under the lock wherever the game works the bones out.
SRWLOCK g_lock = SRWLOCK_INIT;
void* volatile g_model = nullptr;
UInt32 g_count = 0;
bool g_probeActs = false;
bool g_probed[kMostBones] = {};
bool g_posed = false;
bool g_head[kMostBones] = {};
Arm g_arms[2];  // left, right
int g_spine = -1;                  // the spine's first bone: the torso turns about it
bool g_torso[kMostBones] = {};     // and the bones it carries: the chest, the neck, the head, the arms
// The most the torso is turned from the hips the game's animation keeps,
// and moved across towards the runtime's shoulders.
constexpr float kTorsoMostRadians = 1.22f;  // 70 degrees
constexpr float kTorsoMostMetres = 0.3f;
constexpr float kBodyMostMetres = 0.6f;  // the whole figure moved under the view at most so far
bool g_all[kMostBones];                  // every bone (set in TakeModel)
float g_weight = 0.0f;  // how far the player poses the torso and arms (vr/FigureArms.h, BlendBones)

// Counted where the bones are worked out, taken by the game's thread.
volatile LONG g_calls = 0;      // for the figure's model
volatile LONG g_puts = 0;       // the probe's scale written
volatile LONG g_putsHere = 0;   // of them on the game's thread
volatile LONG g_armsPosed = 0;  // arms posed
volatile LONG g_missed[2] = {};  // the most each wrist missed the runtime's by, tenths of the engine's units
volatile LONG g_busy = 0;       // workings out that found the lock taken and left the bones as they were
volatile DWORD g_gameThread = 0;

// Where the figure's arms stood after the last posing, for the log: each
// arm's shoulder, elbow, wrist, and the head's bone. Its own lock.
struct ArmsSeen {
	game::Vector arm[2][3] = {};
	game::Vector head{0.0f, 0.0f, 0.0f};
	game::Vector eyes{0.0f, 0.0f, 0.0f};  // the middle of the eye bones (the head's where they are not found)
	float toes[2] = {0.0f, 0.0f};        // the toes' bones' heights
	bool toesSeen = false;
	bool seen = false;
};
SRWLOCK g_seenLock = SRWLOCK_INIT;
ArmsSeen g_seen;
int g_headBone = -1;
int g_eyeBones[2] = {-1, -1};  // LeftEye, RightEye
int g_toeBones[2] = {-1, -1};  // LeftToe, RightToe

// What of the figure came nearest the view since the last log line
// ([Debug] NearLog; vr/FigureNear.h): the least of each group, the hidden
// head's bone - where its mesh is drawn together - and the most the view
// stood from the eyes. Under g_seenLock.
struct NearSeen {
	NearBone least[kNearGroups];
	float headBone = 0.0f;
	float fromEyes = 0.0f;
	UInt32 frames = 0;
};
NearSeen g_near;
SInt16 g_parents[kMostBones] = {};
SInt16 g_groups[kMostBones] = {};  // kNearSkip, kNearRest, kNearLeftArm, kNearRightArm

void NoteSeen(const WorldBone* bones) {
	ArmsSeen seen;
	for (int side = 0; side < 2; ++side) {
		const ArmBones& b = g_arms[side].bones;
		if (g_arms[side].known) {
			seen.arm[side][0] = bones[b.upper].place;
			seen.arm[side][1] = bones[b.fore].place;
			seen.arm[side][2] = bones[b.hand].place;
		}
	}
	if (g_headBone >= 0 && static_cast<UInt32>(g_headBone) < g_count) {
		seen.head = bones[g_headBone].place;
		seen.eyes = seen.head;
	}
	if (g_eyeBones[0] >= 0 && g_eyeBones[1] >= 0) {
		seen.eyes = (bones[g_eyeBones[0]].place + bones[g_eyeBones[1]].place) * 0.5f;
	}
	seen.toesSeen = g_eyeBones[0] >= 0 && g_eyeBones[1] >= 0 && g_toeBones[0] >= 0 && g_toeBones[1] >= 0;
	if (seen.toesSeen) {
		seen.toes[0] = bones[g_toeBones[0]].place.z;
		seen.toes[1] = bones[g_toeBones[1]].place.z;
	}
	seen.seen = true;
	if (TryAcquireSRWLockExclusive(&g_seenLock)) {
		g_seen = seen;
		ReleaseSRWLockExclusive(&g_seenLock);
	}
}

// The view stands over the figure's place at its eyes' height (vr/ViewBase.h,
// ViewPlace): what of the figure comes near it there.
void NoteNear(void* model, const WorldBone* bones) {
	void* pawn = Field<void*>(model, game::kModelPawn);
	if (!g_nearLog || g_eyeBones[0] < 0 || g_eyeBones[1] < 0 || pawn == nullptr ||
	    !Readable(pawn, game::kActorLocation + sizeof(game::Vector))) {
		return;
	}
	const game::Vector eyes = (bones[g_eyeBones[0]].place + bones[g_eyeBones[1]].place) * 0.5f;
	const game::Vector place = Field<game::Vector>(pawn, game::kActorLocation);
	const game::Vector view{place.x, place.y, eyes.z};
	NearBone found[kNearGroups];
	NearestByGroup(bones, g_parents, g_count, g_groups, view, found);
	const float head = g_headBone >= 0 && static_cast<UInt32>(g_headBone) < g_count ? Length(bones[g_headBone].place - view) : 0.0f;
	const float fromEyes = Length(eyes - view);
	if (!TryAcquireSRWLockExclusive(&g_seenLock)) {
		return;
	}
	for (int g = 0; g < kNearGroups; ++g) {
		if (found[g].bone >= 0 && (g_near.least[g].bone < 0 || found[g].distance < g_near.least[g].distance)) {
			g_near.least[g] = found[g];
		}
	}
	g_near.headBone = g_near.frames == 0 || head < g_near.headBone ? head : g_near.headBone;
	g_near.fromEyes = fromEyes > g_near.fromEyes ? fromEyes : g_near.fromEyes;
	++g_near.frames;
	ReleaseSRWLockExclusive(&g_seenLock);
}

void ScaleMarked(WorldBone* bones, const bool* marked, float scale) {
	for (UInt32 i = 0; i < g_count; ++i) {
		if (marked[i]) {
			bones[i].scale[0] = bones[i].scale[1] = bones[i].scale[2] = scale;
		}
	}
}

void NoteMissed(int side, float missed) {
	const LONG tenths = static_cast<LONG>(missed * 10.0f);
	LONG seen = g_missed[side];
	while (tenths > seen) {
		const LONG was = InterlockedCompareExchange(&g_missed[side], tenths, seen);
		if (was == seen) {
			break;
		}
		seen = was;
	}
}

// After the game has worked the bones out: what the probe and the runtime's
// body want of them.
// The whole figure moved across so its eyes stand over its place, where the
// view is (vr/ViewBase.h): the camera is in its head, not in its back. After
// the torso is posed: its shift and turn carry the head along, and done
// after this they took the eyes up to 18 units from the view - the inside
// of the neck and the head's mesh drawn together at its bone then crossed
// the picture as a dark stretched surface (MEASURED, run win-chasm-near of
// 2026-12-06: in 17 of 20 captures with the view 14 or more from the eyes,
// none of 8 under 14, none of 24 with it in them).
void BodyUnderView(void* model, WorldBone* bones) {
	void* pawn = Field<void*>(model, game::kModelPawn);
	if (g_eyeBones[0] < 0 || g_eyeBones[1] < 0 || pawn == nullptr ||
	    !Readable(pawn, game::kActorLocation + sizeof(game::Vector))) {
		return;
	}
	const game::Vector eyes = (bones[g_eyeBones[0]].place + bones[g_eyeBones[1]].place) * 0.5f;
	MoveBones(bones, g_all, g_count, EyesToPlace(eyes, Field<game::Vector>(pawn, game::kActorLocation), kBodyMostMetres * g_unitsPerMetre));
}

// The torso to the runtime's: moved across to its shoulders, then turned so
// its shoulders' line is the runtime's. The arms hang on it.
void PoseTorso(WorldBone* bones) {
	const Arm& left = g_arms[0];
	const Arm& right = g_arms[1];
	if (!g_torsoOn || g_spine < 0 || !left.known || !left.aimed || !right.known || !right.aimed) {
		return;
	}
	MoveBones(bones, g_torso, g_count,
	          TorsoShift(bones[left.bones.upper].place, bones[right.bones.upper].place, left.target.shoulder, right.target.shoulder,
	                     kTorsoMostMetres * g_unitsPerMetre));
	bool turned = false;
	const Quat torso = TorsoTurn(bones[left.bones.upper].place, bones[right.bones.upper].place, left.target.shoulder,
	                             right.target.shoulder, kTorsoMostRadians, turned);
	if (turned) {
		TurnBones(bones, g_torso, g_count, torso, bones[g_spine].place);
	}
}

// Each arm to the runtime's, then its fingers curled as the player's (the
// thumb stays as the game has it). The palm is on the side of the hand's X
// (Y x Z) for the right hand, the other for the left: DERIVED from the
// protocol's reference pose (world.rs, "Body": palms down, the right hand's
// X down, the left's up).
void PoseArms(WorldBone* bones) {
	for (int side = 0; side < 2; ++side) {
		const Arm& arm = g_arms[side];
		if (!arm.known || !arm.aimed) {
			continue;
		}
		const ArmPosed posed = PoseArm(bones, g_count, arm.bones, arm.masks, arm.target);
		if (!posed.posed) {
			continue;
		}
		InterlockedIncrement(&g_armsPosed);
		NoteMissed(side, posed.missed);
		if (!arm.curled) {
			continue;
		}
		const game::Vector along = bones[arm.bones.middle].place - bones[arm.bones.hand].place;
		const game::Vector thumb = bones[arm.bones.index].place - bones[arm.bones.pinky].place;
		const game::Vector palm = Cross(Normalized(along), Normalized(thumb)) * (side == 1 ? 1.0f : -1.0f);
		for (int finger = 0; finger < 4; ++finger) {
			CurlFinger(bones, g_count, arm.fingers[finger], along, thumb, palm, arm.curl[finger + 1]);
		}
	}
}

void ChangeBones(void* model) {
	WorldBone* bones = Field<WorldBone*>(model, game::kModelWorldBones);
	if (bones == nullptr) {
		return;
	}
	if (g_probeActs) {
		ScaleMarked(bones, g_probed, g_scale);
		InterlockedIncrement(&g_puts);
		if (GetCurrentThreadId() == g_gameThread) {
			InterlockedIncrement(&g_putsHere);
		}
	}
	if (!g_posed) {
		return;
	}
	ScaleMarked(bones, g_head, 0.0f);
	const float weight = g_weight;
	if (weight > 0.0f && g_spine >= 0) {
		// The game's pose of the torso kept for the blend: into a takedown
		// or a climb and out of it the arms glide.
		static thread_local WorldBone s_game[kMostBones];
		for (UInt32 i = 0; i < g_count; ++i) {
			s_game[i] = bones[i];
		}
		PoseTorso(bones);
		BodyUnderView(model, bones);
		PoseArms(bones);
		BlendBones(bones, s_game, g_all, g_count, weight);
		NoteNear(model, bones);
	}
	NoteSeen(bones);
}

int __fastcall WorldPoseHook(void* model, void* /*edx*/, float seconds, UInt32* mask) {
	const bool fresh = model != nullptr && model == g_model && (Field<UInt8>(model, game::kModelFlags) & game::kModelWorldDone) == 0;
	const int result = g_original(model, seconds, mask);
	if (model == nullptr || model != g_model) {
		return result;
	}
	InterlockedIncrement(&g_calls);
	// Never waited for: where the game thread changes what is wanted just
	// now, the bones stay the game's this once.
	if (!TryAcquireSRWLockShared(&g_lock)) {
		InterlockedIncrement(&g_busy);
		return result;
	}
	// Only where the bones were just worked out anew: a call that found them
	// done returned at once, and they carry this frame's changes already.
	if (model == g_model && fresh && (Field<UInt8>(model, game::kModelFlags) & game::kModelWorldDone) != 0) {
		ChangeBones(model);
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
const Skeleton* g_names = nullptr;  // the last read, for the log

// The model's skeleton as the plugin reads it; false where it cannot be read.
bool ReadSkeleton(void* model, Skeleton& out) {
	void* skeleton = Field<void*>(model, game::kModelSkeleton);
	if (skeleton == nullptr || !Readable(skeleton, game::kSkeletonCommonBones + sizeof(void*))) {
		return false;
	}
	out.count = Field<UInt8>(skeleton, game::kSkeletonBoneCount);
	void** bones = Field<void**>(skeleton, game::kSkeletonBones);
	if (out.count == 0 || out.count > kMostBones || bones == nullptr || !Readable(bones, out.count * sizeof(void*))) {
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

// The bone the probe's setting names: a bone's name, or "@n" for slot n of
// the game's bones of common use (only the head's slot, 12, is read).
int ProbedBone(const Skeleton& s) {
	if (g_wanted[0] == '@') {
		return std::atoi(g_wanted + 1) == static_cast<int>(game::kCommonBoneHead) ? s.commonHead : -1;
	}
	return BoneNamed(s.named, s.count, g_wanted);
}

// An arm's bones by their names in the figure's skeleton (MEASURED: run
// win-chasm-bones; docs/engine.md, "The bones of a figure"). Fingers 1, 2, 4
// are taken for the index, the middle and the little finger (finger 0, of
// three bones on the hand's side, the thumb) - DERIVED from the names, a
// common rig's.
bool ArmOf(const Skeleton& s, const char* side, Arm& arm) {
	char name[32];
	const auto find = [&](const char* part) {
		std::snprintf(name, sizeof(name), "%s%s", side, part);
		return BoneNamed(s.named, s.count, name);
	};
	arm.bones = {find("Arm"), find("Forearm"), find("Hand"), find("Finger1"), find("Finger2"), find("Finger4")};
	const ArmBones& b = arm.bones;
	arm.known = b.upper >= 0 && b.fore >= 0 && b.hand >= 0 && b.index >= 0 && b.middle >= 0 && b.pinky >= 0;
	SubtreeOf(s.parents, s.count, b.upper, arm.masks.upper);
	SubtreeOf(s.parents, s.count, b.fore, arm.masks.fore);
	SubtreeOf(s.parents, s.count, b.hand, arm.masks.hand);
	for (int finger = 0; finger < 4; ++finger) {
		const char* const joints[3] = {"", "1", "2"};
		for (int j = 0; j < 3; ++j) {
			char part[16];
			std::snprintf(part, sizeof(part), "Finger%d%s", finger + 1, joints[j]);
			arm.fingers[finger][j] = find(part);
		}
	}
	return arm.known;
}

// A new model for the figure: its skeleton read, the bones to change marked.
void TakeModel(void* model) {
	static Skeleton s_skeleton;
	Skeleton& s = s_skeleton;
	g_names = &s;
	const bool read = model != nullptr && ReadSkeleton(model, s);
	const int probed = read && g_wanted[0] != '\0' ? ProbedBone(s) : -1;
	const int head = read ? (s.commonHead >= 0 ? s.commonHead : BoneNamed(s.named, s.count, "Head")) : -1;
	AcquireSRWLockExclusive(&g_lock);
	g_count = read ? s.count : 0;
	const UInt32 marked = SubtreeOf(s.parents, g_count, probed, g_probed);
	const UInt32 headBones = SubtreeOf(s.parents, g_count, g_body ? head : -1, g_head);
	const bool left = read && g_body && ArmOf(s, "Left", g_arms[0]);
	const bool right = read && g_body && ArmOf(s, "Right", g_arms[1]);
	g_model = marked != 0 || headBones != 0 ? model : nullptr;
	g_headBone = head;
	for (UInt32 i = 0; i < kMostBones; ++i) {
		g_all[i] = true;
	}
	g_spine = read && g_body ? BoneNamed(s.named, s.count, "Spine") : -1;
	SubtreeOf(s.parents, g_count, g_spine, g_torso);
	g_eyeBones[0] = read ? BoneNamed(s.named, s.count, "LeftEye") : -1;
	g_eyeBones[1] = read ? BoneNamed(s.named, s.count, "RightEye") : -1;
	g_toeBones[0] = read ? BoneNamed(s.named, s.count, "LeftToe") : -1;
	g_toeBones[1] = read ? BoneNamed(s.named, s.count, "RightToe") : -1;
	for (UInt32 i = 0; i < kMostBones; ++i) {
		g_parents[i] = i < g_count ? s.parents[i] : -1;
		g_groups[i] = i < g_count && !g_head[i] ? kNearRest : kNearSkip;
		for (int side = 0; side < 2 && g_groups[i] == kNearRest; ++side) {
			const Arm& arm = g_arms[side];
			// The arm and its collarbone, the upper arm's parent.
			if (arm.known && (arm.masks.upper[i] || static_cast<int>(i) == s.parents[arm.bones.upper])) {
				g_groups[i] = side == 0 ? kNearLeftArm : kNearRightArm;
			}
		}
	}
	ReleaseSRWLockExclusive(&g_lock);
	if (model == nullptr) {
		return;
	}
	if (!read) {
		BLVR_LOG("Bones: the figure's model %p has no skeleton to read - nothing is changed", model);
		return;
	}
	SaySkeleton(model, s);
	if (g_wanted[0] != '\0') {
		BLVR_LOG("Bones: the probe's bone \"%s\" is %d (%s) - with it %u bone(s) get the scale %.3f in the world", g_wanted, probed,
		         probed >= 0 ? s.names[probed] : "none", marked, g_scale);
	}
	if (g_body) {
		BLVR_LOG("Body: the figure's head is bone %d, %u bone(s) with it hidden in first person; its left arm %s, its right arm %s; "
		         "its eyes %d and %d; its spine %d; its toes %d and %d",
		         head, headBones, left ? "found" : "NOT found", right ? "found" : "NOT found", g_eyeBones[0], g_eyeBones[1], g_spine,
		         g_toeBones[0], g_toeBones[1]);
	}
}

// The runtime's arm, upper arm, lower arm and hand, in the engine's space.
bool AimOf(const chasm::LinkBody& body, UInt32 upper, UInt32 lower, UInt32 hand, ArmTarget& out) {
	EngineAxes axes[3];
	const UInt32 joints[3] = {upper, lower, hand};
	for (int i = 0; i < 3; ++i) {
		if (!TrackingInEngineNow(chasm::FromLink(body.joints[joints[i]]), axes[i])) {
			return false;
		}
	}
	// A joint's Y and Z in the engine's space: its "up" and its "forward"
	// (vr/ChasmLink.h, LinkBody; vr/VrMath.h, AxesInEngine).
	out = {axes[0].location, axes[1].location, axes[2].location, axes[2].up, axes[2].forward};
	return true;
}

// The runtime's head joint in the engine's space, for the log.
game::Vector g_runtimeHead{0.0f, 0.0f, 0.0f};

// The figure's eyes from its place, followed smoothly (vr/ViewBase.h): where
// the view stands while it is posed. The game's thread's.
EyesFollow g_eyes;
game::Vector g_eyesSeen{0.0f, 0.0f, 0.0f};  // the last seen, unfollowed, for the log
float g_eyesOverFeet = 0.0f;  // metres, 0: not known (vr/FigureCrouch.h)

void FollowEyes(void* figure, bool posed, double now) {
	static double s_last = 0.0;
	const float seconds = static_cast<float>(now - s_last);
	s_last = now;
	ArmsSeen seen;
	const bool read = posed && TryAcquireSRWLockShared(&g_seenLock);
	if (read) {
		seen = g_seen;
		ReleaseSRWLockShared(&g_seenLock);
	}
	if (!posed || figure == nullptr || !Readable(figure, game::kActorLocation + sizeof(game::Vector))) {
		g_eyes.Forget();
		g_eyesOverFeet = 0.0f;
		return;
	}
	if (!read || !seen.seen) {
		return;  // as followed so far
	}
	g_eyesOverFeet = EyesOverFeet(seen.toesSeen, seen.eyes.z, seen.toes[0], seen.toes[1], g_unitsPerMetre);
	g_eyesSeen = seen.eyes - Field<game::Vector>(figure, game::kActorLocation);
	// Held up while the runtime's crouch by the player's duck crouches Sam:
	// the view went down with the head already.
	g_eyes.Step(EyesForView(g_eyesSeen, FigureViewHoldNow(), g_unitsPerMetre), seconds);
}

// The yaw the figure faces: the runtime's hips', in the engine's space
// (vr/DirectWalk.h, FacingYaw). The game's thread's.
SInt32 g_facing = 0;
bool g_facingKnown = false;

// Each tick: the runtime's arms for the figure's, and whether it is posed.
void AimArms(bool posed) {
	chasm::LinkBody body;
	const bool given = posed && RuntimeBody(body);
	EngineAxes head;
	if (given && TrackingInEngineNow(chasm::FromLink(body.joints[chasm::joint::kHead]), head)) {
		g_runtimeHead = head.location;
	}
	EngineAxes hips;
	g_facingKnown = given && TrackingInEngineNow(chasm::FromLink(body.joints[chasm::joint::kHips]), hips) &&
	                FacingYaw(hips.forward, g_facing);
	ArmTarget left, right;
	const bool leftAimed = given && AimOf(body, chasm::joint::kLeftUpperArm, chasm::joint::kLeftLowerArm, chasm::joint::kLeftHand, left);
	const bool rightAimed =
	    given && AimOf(body, chasm::joint::kRightUpperArm, chasm::joint::kRightLowerArm, chasm::joint::kRightHand, right);
	// The game's thread does not wait for the workings out: while one reads,
	// the arms keep the last tick's aim.
	static bool s_drawn = false;
	if (TryAcquireSRWLockExclusive(&g_lock)) {
		g_posed = posed && g_model != nullptr;
		g_arms[0].target = left;
		g_arms[0].aimed = leftAimed;
		g_arms[1].target = right;
		g_arms[1].aimed = rightAimed;
		for (int side = 0; side < 2; ++side) {
			g_arms[side].curled = given;
			for (int f = 0; f < 5 && given; ++f) {
				g_arms[side].curl[f] = body.fingers[side].curl[f];
			}
		}
		s_drawn = g_posed;
		ReleaseSRWLockExclusive(&g_lock);
	}
	const bool drawn = s_drawn;
	RuntimeGameDrawsBody(drawn);
	static int s_said = -1;
	const int now = !posed ? 0 : !given ? 1 : leftAimed && rightAimed ? 2 : 3;
	if (now != s_said) {
		s_said = now;
		static const char* const kSaid[] = {"the figure has its own pose (third person, a directed shot, or not set)",
		                                    "the runtime gives no body - the figure is drawn without its head, its arms the game's",
		                                    "the figure is posed by the runtime's body: no head, its arms to the player's hands",
		                                    "the runtime's arms are not all in the engine's space - only those that are are posed"};
		BLVR_LOG("Body: %s", kSaid[now]);
	}
}

void Say(const char* what, const game::Vector& v) { BLVR_LOG("Body:   %-34s (%.0f %.0f %.0f)", what, v.x, v.y, v.z); }

// Where the runtime's arms are and where the figure's stood, in the engine's
// space (the view's place is in the gaze's lines, [Debug] AimLog).
void SaySeen() {
	if (!TryAcquireSRWLockShared(&g_seenLock)) {
		return;
	}
	const ArmsSeen seen = g_seen;
	ReleaseSRWLockShared(&g_seenLock);
	// The targets are the game's thread's own: written only here, on it.
	const ArmTarget targets[2] = {g_arms[0].target, g_arms[1].target};
	if (!seen.seen) {
		return;
	}
	Say("the runtime's head", g_runtimeHead);
	Say("the figure's head bone", seen.head);
	game::Vector followed;
	if (g_eyes.Known(followed)) {
		Say("the figure's eyes from its place", g_eyesSeen);
		Say("the view from its place", followed);
		BLVR_LOG("Body:   %-34s %.2f m", "the figure's eyes over its toes", g_eyesOverFeet);
	}
	const char* const sides[2] = {"left", "right"};
	const char* const joints[3] = {"shoulder", "elbow", "wrist"};
	for (int side = 0; side < 2; ++side) {
		const game::Vector runtime[3] = {targets[side].shoulder, targets[side].elbow, targets[side].wrist};
		for (int j = 0; j < 3; ++j) {
			char what[48];
			std::snprintf(what, sizeof(what), "%s %s: runtime", sides[side], joints[j]);
			Say(what, runtime[j]);
			std::snprintf(what, sizeof(what), "%s %s: figure", sides[side], joints[j]);
			Say(what, seen.arm[side][j]);
		}
	}
}

// The switches as they are now: a key may turn them over in a run
// (vr/TrialKeys.h). The body switched on or off takes the model anew - its
// head and arms marked or not - and its view and blend from the start.
void* g_takenModel = nullptr;

void TakeSwitches(const Settings& settings) {
	g_torsoOn = settings.figureTorso;
	g_ownTakedown = settings.takedownOwnBody;
	g_duckLowersView = settings.duckLowersView;
	if (settings.figureBody == g_body) {
		return;
	}
	g_body = settings.figureBody;
	g_takenModel = nullptr;
	g_eyes.Forget();
	g_eyesOverFeet = 0.0f;
	g_weight = 0.0f;
	if (!g_body) {
		RuntimeGameDrawsBody(false);
	}
	BLVR_LOG("Body: [VR] FigureBody is %s now", g_body ? "on - the figure is posed by the runtime's body" : "off - the figure is the game's");
}

void SayCounts(double now) {
	static double s_said = 0.0;
	if (now - s_said < 5.0) {
		return;
	}
	s_said = now;
	const LONG calls = InterlockedExchange(&g_calls, 0);
	if (g_wanted[0] != '\0') {
		const LONG puts = InterlockedExchange(&g_puts, 0);
		const LONG here = InterlockedExchange(&g_putsHere, 0);
		BLVR_LOG("Bones: in 5 s the figure's bones were worked out %ld time(s); the scale was written %ld time(s), %ld on the game's "
		         "thread",
		         calls, puts, here);
	}
	if (g_body) {
		const LONG arms = InterlockedExchange(&g_armsPosed, 0);
		const LONG busy = InterlockedExchange(&g_busy, 0);
		if (busy != 0) {
			BLVR_LOG("Body: in 5 s %ld working(s) out of the bones left as the game had them - the lock was taken", busy);
		}
		const LONG left = InterlockedExchange(&g_missed[0], 0), right = InterlockedExchange(&g_missed[1], 0);
		if (arms != 0) {
			BLVR_LOG("Body: in 5 s %ld arm(s) posed in %ld working(s) out of the bones; the wrists at most %.1f (left) and %.1f (right) of "
			         "the engine's units from the player's",
			         arms, calls, left / 10.0f, right / 10.0f);
			SaySeen();
		}
	}
}

// Twice a second: what came nearest the view ([Debug] NearLog).
void SayNear(double now) {
	static double s_said = 0.0;
	if (!g_nearLog || now - s_said < 0.5) {
		return;
	}
	s_said = now;
	if (!TryAcquireSRWLockExclusive(&g_seenLock)) {
		return;
	}
	const NearSeen seen = g_near;
	g_near = {};
	ReleaseSRWLockExclusive(&g_seenLock);
	if (seen.frames == 0) {
		return;
	}
	const auto name = [](int bone) {
		return g_names != nullptr && bone >= 0 && static_cast<UInt32>(bone) < g_names->count && g_names->named[bone] != nullptr
		           ? g_names->named[bone]
		           : "-";
	};
	const NearBone* l = seen.least;
	BLVR_LOG("Near: in %u frame(s) nearest the view - the body %s %.0f, the left arm %s %.0f, the right arm %s %.0f; the head's "
	         "bone %.0f; the view at most %.0f from the eyes",
	         seen.frames, name(l[kNearRest].bone), l[kNearRest].distance, name(l[kNearLeftArm].bone), l[kNearLeftArm].distance,
	         name(l[kNearRightArm].bone), l[kNearRightArm].distance, seen.headBone, seen.fromEyes);
}

}  // namespace

void InstallFigureBones(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings) {
	(void)image;
	if (settings.boneProbe[0] == '\0' && !settings.figureBody && !TrialKeyFor(settings, "VR.FigureBody")) {
		return;
	}
	if (!mem::InstallEntryDetour("AnimWorldPose", sites.Get(game::Site::AnimWorldPose), game::kAnimWorldPoseEntry,
	                             sizeof(game::kAnimWorldPoseEntry), reinterpret_cast<void*>(&WorldPoseHook),
	                             reinterpret_cast<void**>(&g_original))) {
		g_original = nullptr;
		BLVR_LOG("Bones: the function that works a model's bones out is not hooked - the figure's bones stay the game's");
		return;
	}
	strncpy_s(g_wanted, settings.boneProbe, _TRUNCATE);
	g_scale = settings.boneProbeScale;
	g_from = settings.boneProbeFrom;
	g_until = settings.boneProbeUntil;
	g_body = settings.figureBody;
	g_torsoOn = settings.figureTorso;
	g_nearLog = settings.nearLog;
	g_duckLowersView = settings.duckLowersView;
	g_ownTakedown = settings.takedownOwnBody;
	g_unitsPerMetre = settings.worldUnitsPerMetre;
	if (g_wanted[0] != '\0') {
		BLVR_LOG("Bones: the probe is set - bone \"%s\" and those under it get the scale %.3f from second %.0f%s%.0f", g_wanted,
		         g_scale, g_from, g_until > 0.0f ? " to " : "", g_until);
	}
	if (g_body) {
		BLVR_LOG("Body: [VR] FigureBody - in first person the figure is drawn, posed by the runtime's body");
	}
}

bool FigureEyesNow(game::Vector& eyes) { return g_body && g_eyes.Known(eyes); }

float FigureEyesOverFeetNow() { return g_body ? g_eyesOverFeet : 0.0f; }

float FigureViewHoldNow() { return ViewHold(RuntimeHeightComp(), RuntimeDuckDepth(), g_duckLowersView); }

bool FigureFacingNow(SInt32& yaw) {
	yaw = g_facing;
	return g_body && g_facingKnown;
}

void UpdateFigureBones(const Settings& settings, void* figure, bool posed) {
	if (g_original == nullptr) {
		return;
	}
	g_gameThread = GetCurrentThreadId();
	TakeSwitches(settings);
	void* model = ModelOf(figure);
	if (model != g_takenModel) {
		g_takenModel = model;
		TakeModel(model);
	}
	const double now = log::Seconds();
	const bool acts = g_wanted[0] != '\0' && ProbeActs(static_cast<float>(now), g_from, g_until);
	bool changed = false;
	if (acts != g_probeActs && TryAcquireSRWLockExclusive(&g_lock)) {
		changed = true;
		g_probeActs = acts;
		ReleaseSRWLockExclusive(&g_lock);
	}
	if (changed) {
		BLVR_LOG("Bones: the probe %s", acts ? "acts from now on" : "acts no longer");
	}
	if (g_body) {
		AimArms(posed);
		FollowEyes(figure, posed, now);
		// The player poses torso and arms while the figure walks; in a
		// takedown, a climb, cover, the game's animation shows, glided into.
		static double s_last = now;
		const bool player = posed && PlayerPoses(FigureMoveNow(figure), g_ownTakedown);
		g_weight = BlendWeightStep(g_weight, player, static_cast<float>(now - s_last));
		s_last = now;
		static bool s_player = false;
		if (player != s_player) {
			s_player = player;
			BLVR_LOG("Body: %s", player ? "the player poses the torso and the arms" : "the game's animation poses the torso and the arms");
		}
	}
	SayCounts(now);
	SayNear(now);
}

}  // namespace blvr::vr
