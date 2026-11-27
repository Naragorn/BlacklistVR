#pragma once

#include "core/Types.h"
#include "game/EngineTypes.h"

namespace blvr::game {

// Where things lie in the engine's objects, as far as BlacklistVR reads or
// writes them. Each offset names where it was read: an address is the
// instruction in Blacklist_DX11_game.exe that uses it; "Fusion Fix" is
// ThirteenAG/WidescreenFixesPack source/SplinterCellBlacklist.FusionFix at
// 97af741. The offsets are the same in Blacklist_game.exe where the Fusion
// Fix uses them for both; the others are UNVERIFIED there.

// --- UGameEngine (from GetEngine) -------------------------------------
constexpr UInt32 kEngineClient = 0x44;           // UWindowsClient*  (Fusion Fix; 0x005BBCB8)

// --- UWindowsClient ---------------------------------------------------
constexpr UInt32 kClientViewports = 0x2C;        // UViewport**      (Fusion Fix; 0x005BBCD0)
constexpr UInt32 kClientViewportCount = 0x30;    //                  (Fusion Fix; 0x005BBCBF)

// --- UViewport ----------------------------------------------------------
constexpr UInt32 kViewportActor = 0x30;          // the player controller (Fusion Fix; 0x005BBB2E)
constexpr UInt32 kViewportSizeX = 0x4A0;         // 0x005ACD17
constexpr UInt32 kViewportSizeY = 0x4A4;         // 0x005ACD23
// The projection's optional parts, read by the scene's matrix update
// (0x0058FD70) and handed to the projection builder (0x0162B590):
constexpr UInt32 kViewportScaleX = 0x4E8;        // with ScaleY: scales the projection (builder flag 1)
constexpr UInt32 kViewportScaleY = 0x4EC;
constexpr UInt32 kViewportSubFrustum = 0x4F0;    // != 0: cut a rectangle out of the frustum (builder flag 4)
constexpr UInt32 kViewportSubLeft = 0x4F4;       // float, fractions of the symmetric frustum's half extents
constexpr UInt32 kViewportSubRight = 0x4F8;
constexpr UInt32 kViewportSubTop = 0x4FC;        // positive is up (0x00669006 negates the pixel fraction)
constexpr UInt32 kViewportSubBottom = 0x500;
constexpr UInt32 kViewportFullX = 0x504;         // the frame the symmetric frustum belongs to
constexpr UInt32 kViewportFullY = 0x508;
constexpr UInt32 kViewportPixelAspect = 0x50C;   // != 0: the pixel aspect comes from the client (0x005ACD2F)
constexpr UInt32 kViewportFovByAspect = 0x520;   // != 0: the field of view is widened by the aspect (0x005ACC9D)

// --- The video options block (LeadVideoOptions) ----------------------------
// (ApplyOptions 0x0066FB10 reads the mode at [1Dh], the mode's width at
// [21h + mode] and height at [25h + mode], dwords, and copies 55h dwords;
// Fusion Fix Window.ixx: Size 154h, Mode 74h, Width 84h, Height 94h)
constexpr UInt32 kVideoOptionsSize = 0x154;
constexpr UInt32 kVideoOptionsMode = 0x74;       // 0 windowed, 1 exclusive fullscreen, 2 borderless
constexpr UInt32 kVideoOptionsWidth = 0x84;      // + 4 * mode
constexpr UInt32 kVideoOptionsHeight = 0x94;     // + 4 * mode

// --- FCameraSceneNode (its constructors; two of them agree on each) ---------
constexpr UInt32 kSceneNodeSizeX = 0x2F8;        // int, the viewport's width  (0x005ACD1D; 0x005AD195)
constexpr UInt32 kSceneNodeSizeY = 0x2FC;        // int, the viewport's height (0x005ACD29; 0x005AD1A1)
constexpr UInt32 kSceneNodePixelAspect = 0x300;  // float (0x005ACD52; 0x005AD1CA)

// --- UD3DRenderDevice (SetRes, 0x00A83640) ---------------------------------
constexpr UInt32 kDeviceMode = 0xB0;             // 0 windowed, 1 exclusive fullscreen, 2 borderless
constexpr UInt32 kDeviceWidth = 0xB4;
constexpr UInt32 kDeviceHeight = 0xB8;
constexpr SInt32 kModeWindowed = 0;
constexpr SInt32 kModeBorderless = 2;

// --- AActor --------------------------------------------------------------
// A player controller's place and direction are the camera's (0x00D0DE00
// copies them out as the view; 0x00664A10 reads them the same way).
constexpr UInt32 kActorLocation = 0x9C;          // FVector
constexpr UInt32 kActorRotation = 0xA8;          // FRotator

// --- The player's camera object (GetActorCamera, controller +6A4h) ---------
// Fusion Fix Camera.ixx calls it CameraImpl: its owner at +1Ch, the camera
// mode's entity at +2Ch with the kind at +8 and the mode at +0Ch.
constexpr UInt32 kCameraEntity = 0x2C;
constexpr UInt32 kCameraEntityKind = 0x08;
constexpr UInt32 kCameraEntityMode = 0x0C;
// The heading and the pitch the camera is steered to, engine units. READ in
// 0x00D71E80 only (the look input is added to them there: +6Ch with the
// horizontal axis, +70h with the vertical); UNVERIFIED at run time until the
// camera probe has shown them move.
constexpr UInt32 kCameraYaw = 0x6C;
constexpr UInt32 kCameraPitch = 0x70;

// A camera the game directs itself - a film, a scripted shot: kind 8, or kind
// 2 with one of three modes (Fusion Fix CameraFrame.ixx, Cinematic).
inline bool IsCinematicCamera(SInt32 kind, SInt32 mode) {
	return kind == 8 || (kind == 2 && (mode == 248 || mode == 249 || mode == 250));
}

// --- The view a viewport is rendered with (built by 0x00664A10) ---------
// The render functions take a pointer to this; BlacklistVR changes the place
// and the direction per eye and puts them back.
struct ViewInfo {
	void* viewport;       // +0x00
	void* viewActor;      // +0x04
	Vector location;      // +0x08
	Rotator rotation;     // +0x14
};
static_assert(sizeof(ViewInfo) == 0x20, "the part of the view BlacklistVR knows is 32 bytes");

template <typename T>
inline T& Field(void* object, UInt32 offset) {
	return *reinterpret_cast<T*>(static_cast<UInt8*>(object) + offset);
}

}  // namespace blvr::game
