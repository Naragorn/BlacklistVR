#pragma once

#include "core/Types.h"

namespace blvr::vr::chasm {

// What blvr_chasm.dll takes and gives: the Chasms VR Framework's runtime
// (RustVR) behind a C interface (chasm/src/lib.rs has the other side; the
// sizes are checked on both). Everything is as the framework's protocol has
// it: tracking space is LEFT-handed - x to the right, y up, z FORWARD -
// in metres, with the floor at y = 0; a rotation is a quaternion (x, y, z, w).
// vr/ChasmSpace.h turns it into the plugin's own.

// Changes with the interface; another one is refused.
constexpr UInt32 kAbi = 11;

struct LinkPose {
	float pos[3] = {0.0f, 0.0f, 0.0f};
	UInt32 valid = 0;  // not zero: tracked
	float rot[4] = {0.0f, 0.0f, 0.0f, 1.0f};
};

// A field of view as tangents from the view axis: left and down negative.
struct LinkFov {
	float left = -1.0f, right = 1.0f, up = 1.0f, down = -1.0f;
};

// How the runtime wants tracking space mapped into the world (the protocol's
// TrackingControl). Of these the plugin takes the recenter count so far.
struct LinkControl {
	UInt32 recenterSeq = 0;
	UInt32 flags = 0;
	float turnTotal = 0.0f;
	float worldScale = 1.0f;
	float heightOffset = 0.0f;
	float heightComp = 0.0f;
	float roomLimit = 0.0f;
	float carryStep = 0.0f;
};

// The runtime's flags of a frame.
constexpr UInt32 kFrameActive = 1u << 0;       // tracking is valid and the runtime wants the game in VR
constexpr UInt32 kFrameSimulated = 1u << 2;    // a simulated headset (tests)
constexpr UInt32 kFrameRuntimeMenu = 1u << 4;  // the runtime's own menu has the controllers

struct LinkFrame {
	UInt64 frameIndex = 0;
	UInt32 flags = 0;
	float dt = 0.0f;
	float refreshHz = 0.0f;
	UInt32 connected = 0;  // the runtime has acknowledged the adapter
	UInt32 eyeSize[2] = {0, 0};
	LinkPose hmd;
	LinkPose eyes[2];
	LinkFov fov[2];
	LinkControl tracking;
};

// What the player's hands ask for in a frame (the protocol's Intents, the
// parts a game without objects of its own in the runtime goes by). An action
// is a number of the protocol's (vr/HandInput.h names those the game has a
// key for): bit n of `held` while it is held, presses[n] one more for every
// press.
constexpr UInt32 kHandsWeapon = 1u << 0;      // a gun is in the hand: sightOrigin, aimDir and muzzle are its line
constexpr UInt32 kHandsAds = 1u << 2;         // and its sight is at the eye
constexpr UInt32 kHandsMenuMode = 1u << 4;    // the game's menu is a panel: the hands work the menu, not the game
constexpr UInt32 kHandsCursor = 1u << 5;      // the laser is on the menu's panel (cursorUv)
constexpr UInt32 kHandsCursorDown = 1u << 6;  // and its trigger is pulled

struct LinkHands {
	UInt64 frameIndex = 0;
	UInt64 held = 0;
	UInt32 flags = 0;
	float fire = 0.0f;                    // the firing hand's trigger, 0..1
	float moveXy[2] = {0.0f, 0.0f};       // x to the right, y forward, by where the head looks
	float cursorUv[2] = {0.0f, 0.0f};     // on the menu's panel, from its upper left corner
	float scroll = 0.0f;                  // notches a second, up positive
	float zoom = 1.0f;
	float sightOrigin[3] = {0.0f, 0.0f, 0.0f};  // tracking space: where shots start,
	float aimDir[3] = {0.0f, 0.0f, 1.0f};       // the way they go,
	float muzzle[3] = {0.0f, 0.0f, 0.0f};       // and the gun's mouth
	float duck = 0.0f;                    // metres the player ducks under upright while that crouches the game
	float weaponToTracking[16] = {};
	UInt16 presses[64] = {};
};

// The gun the runtime's hands get (blvr_chasm_gun), and the gun as the
// runtime has it (the protocol's ObjectState, the parts the game goes by).
constexpr UInt32 kGunNone = 0;
constexpr UInt32 kGunPistol = 1;  // bits: blvr_chasm_gun takes any of them together
constexpr UInt32 kGunRifle = 2;   // the long gun, over the right shoulder

constexpr UInt32 kGunTracking = 1u << 1;   // its pose is in tracking space
constexpr UInt32 kGunHeldLeft = 1u << 2;
constexpr UInt32 kGunHeldRight = 1u << 3;
constexpr UInt32 kGunHolstered = 1u << 4;
// LinkGun::chambered: a live round in a chamber (READ: the protocol's
// world.rs, CHAMBER_LIVE_MASK; a gun that cycles itself sets bit 0 alone).
constexpr UInt32 kChamberLive = 0xFFFFu;

struct LinkGun {
	UInt32 flags = 0;
	UInt32 shots = 0;       // rounds fired so far: each one more is a shot
	UInt32 rounds = 0;      // in the seated magazine
	UInt32 chambered = 0;
	LinkPose pose;          // the gun's own origin
	UInt32 generation = 0;  // one more for every time the gun was registered: its counts start again
	UInt32 kind = 0;        // kGunPistol or kGunRifle: written by the plugin (the link leaves it 0)
};

// The textures of the slot to render into (ID3D11Texture2D of the game's
// device, the runtime's to keep).
struct LinkSlot {
	void* eyes[2] = {nullptr, nullptr};
	void* hud = nullptr;
	UInt32 eyeWidth = 0, eyeHeight = 0;
	UInt32 hudWidth = 0, hudHeight = 0;
	UInt32 format = 0;  // DXGI_FORMAT as created, a typeless one
	UInt32 generation = 0;
};

// world = anchor + turn(bodyYaw) * (tracking - origin) * worldPerMetre, the
// world in metres with the protocol's axes (x right, y up, z forward).
struct LinkMap {
	float origin[3] = {0.0f, 0.0f, 0.0f};
	float bodyYaw = 0.0f;
	float anchor[3] = {0.0f, 0.0f, 0.0f};
	float worldPerMetre = 0.0f;
};

constexpr UInt32 kSlotStereo = 1u << 0;
constexpr UInt32 kSlotHud = 1u << 1;   // the HUD texture holds the game's interface (premultiplied alpha)
constexpr UInt32 kSlotMenu = 1u << 2;  // ... the game's whole picture: a menu, a loading screen
// What is asked for beside the eyes' textures (the protocol's TGT_*).
constexpr UInt32 kTargetHud = 1u << 1;

struct LinkSubmit {
	UInt64 frameIndex = 0;
	UInt32 flags = 0;
	float hudAspect = 0.0f;
	LinkPose eyePose[2];
	LinkFov fov[2];
	LinkMap eyeMap[2];
};

// The protocol's TrackingState: the mapping as it was last applied.
struct LinkTracking {
	float origin[3] = {0.0f, 0.0f, 0.0f};
	float bodyYaw = 0.0f;
	float roomOffset[2] = {0.0f, 0.0f};
	float worldPerMetre = 0.0f;
	UInt32 appliedRecenter = 0;
	float lookYaw = 0.0f;
	float lookPitch = 0.0f;
	float appliedTurn = 0.0f;
	float pad = 0.0f;
	float anchor[3] = {0.0f, 0.0f, 0.0f};
	float pad2 = 0.0f;
};

constexpr UInt32 kStateInGame = 1u << 0;
constexpr UInt32 kStateMenu = 1u << 1;
constexpr UInt32 kStateLoading = 1u << 2;
constexpr UInt32 kStateScripted = 1u << 3;
constexpr UInt32 kStateCrouched = 1u << 5;    // the game's body crouches (GS_CROUCHED)
constexpr UInt32 kStateDrawsBody = 1u << 8;   // the game draws the player itself: the runtime draws no body
constexpr UInt32 kStatePlayerRig = 1u << 10;

struct LinkState {
	UInt32 flags = 0;
	float eyeAboveFeet = 0.0f;
	float gameZoom = 1.0f;
	UInt32 pad = 0;
	long long timeQpc = 0;  // QueryPerformanceCounter ticks; 0: now
	LinkTracking tracking;
};

static_assert(sizeof(LinkPose) == 32 && sizeof(LinkFov) == 16 && sizeof(LinkControl) == 32 && sizeof(LinkMap) == 32,
              "blvr_chasm.dll's small structures");
static_assert(sizeof(LinkFrame) == 192 && sizeof(LinkSubmit) == 176 && sizeof(LinkTracking) == 64 && sizeof(LinkState) == 88,
              "blvr_chasm.dll's structures");
static_assert(sizeof(LinkHands) == 280, "blvr_chasm.dll's account of the hands");
static_assert(sizeof(LinkGun) == 56, "blvr_chasm.dll's account of the gun");

// The player's body as the runtime solved it (blvr_chasm_body): 22 joints,
// each the place and turn of its canonical frame in tracking space - READ in
// the protocol's world.rs, "Body": a joint's rotation has the frame's X, Y,
// Z as its columns, Y along the bone towards the child (the fingers, the
// foot, up the spine), Z forward in the reference pose (a T-pose facing +Z),
// for a hand its thumb's side; X = Y x Z.
constexpr UInt32 kJointCount = 22;
namespace joint {
constexpr UInt32 kHips = 0, kSpine = 1, kChest = 2, kUpperChest = 3, kNeck = 4, kHead = 5, kLeftShoulder = 6,
                 kLeftUpperArm = 7, kLeftLowerArm = 8, kLeftHand = 9, kRightShoulder = 10, kRightUpperArm = 11,
                 kRightLowerArm = 12, kRightHand = 13;
}  // namespace joint
constexpr UInt32 kBodyValid = 1;  // the protocol's BODY_VALID

// A piece of the interface's picture the runtime shows on its own
// (blvr_chasm_hud; the protocol's HudElement, READ in its hud.rs): its role,
// HUDE_* flags, the rectangle (u0, v0, u1, v1; 0..1 from the upper left), its
// scale and opacity (0: 1).
constexpr UInt32 kHudHints = 2, kHudAmmo = 3, kHudStatus = 4, kHudPrompts = 6;  // the protocol's HUD_*
constexpr UInt32 kHudRestHidden = 1;  // HUDL_REST_HIDDEN: what no piece covers is not drawn

struct LinkHudPiece {
	UInt32 role = 0;
	UInt32 flags = 0;
	float uv[4] = {};
	float scale = 0.0f;
	float opacity = 0.0f;
};
static_assert(sizeof(LinkHudPiece) == 32, "blvr_chasm.dll's account of a piece of the interface");

// A hand's fingers (the protocol's Fingers): how far each is closed, thumb,
// index, middle, ring, pinky, 0 open .. 1 closed; how far they are spread.
struct LinkFingers {
	float curl[5] = {};
	float splay = 0.0f;
	float pad[2] = {};
};

struct LinkBody {
	UInt64 frameIndex = 0;
	UInt32 flags = 0;
	UInt32 visibility = 0;
	float eyeHeight = 0.0f;
	float scale = 0.0f;
	LinkPose joints[kJointCount];
	LinkFingers fingers[2];  // left, right
};
static_assert(sizeof(LinkBody) == 24 + 32 * kJointCount + 64, "blvr_chasm.dll's account of the body");

// The library's functions (cdecl), as it exports them.
using LogFn = void(__cdecl*)(const char*);
struct LinkApi {
	UInt32(__cdecl* abi)() = nullptr;
	int(__cdecl* open)(const char* name, LogFn log) = nullptr;
	int(__cdecl* frame)(UInt32 waitMs, LinkFrame* out) = nullptr;
	void(__cdecl* request)(UInt32 colorFormat, UInt32 flags, UInt32 eyeWidth, UInt32 eyeHeight, UInt32 hudWidth,
	                       UInt32 hudHeight) = nullptr;
	int(__cdecl* attach)(void* device) = nullptr;
	int(__cdecl* begin)(LinkSlot* out) = nullptr;
	int(__cdecl* submit)(const LinkSubmit* submit) = nullptr;
	void(__cdecl* state)(const LinkState* state) = nullptr;
	int(__cdecl* hands)(LinkHands* out) = nullptr;
	void(__cdecl* gun)(UInt32 kind) = nullptr;
	// The game's ammunition for that gun: in the gun, in reserve, a full
	// magazine's. A capacity of 0 says "not known now".
	void(__cdecl* gunAmmo)(UInt32 gun, UInt32 magazine, UInt32 chambered, UInt32 reserve, UInt32 capacity) = nullptr;
	int(__cdecl* gunState)(UInt32 gun, LinkGun* out) = nullptr;
	void(__cdecl* gunFire)(UInt32 gun, UInt32 automatic, float roundsPerSecond) = nullptr;
	int(__cdecl* body)(LinkBody* out) = nullptr;
	void(__cdecl* hud)(UInt32 flags, const LinkHudPiece* pieces, UInt32 count) = nullptr;
	void(__cdecl* close)() = nullptr;
};

}  // namespace blvr::vr::chasm
