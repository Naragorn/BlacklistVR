#pragma once

#include "game/SiteResolve.h"

namespace blvr::game {

// The code sites of the game BlacklistVR knows, and how each is found.
//
// This table is the address authority. Every entry names two sources that
// agree: where the address or pattern comes from, and what the disassembly of
// the shipped executables shows there. The addresses in the comments are
// Blacklist_DX11_game.exe (SHA-256 c6b9f330...) / Blacklist_game.exe
// (158efc5d...), Steam build 11456152, read with tools/pescan.py on
// 2026-11-27. "Fusion Fix" is ThirteenAG/WidescreenFixesPack,
// source/SplinterCellBlacklist.FusionFix at 97af741 (2026-11-27).
enum class Site : UInt32 {
	// uint8_t* GetEngine(): cdecl, returns the UGameEngine.
	// 0x00532210 / 0x007DB550. Fusion Fix Splitscreen.ixx `engine`; the
	// function reads two globals and returns one of them.
	GetEngine,

	// The four constructors of FCameraSceneNode (RTTI .?AVFCameraSceneNode@@,
	// vtable 0x029A0FF4 written at +0x42 of the first). thiscall, the node in
	// ecx. They start alike and follow each other in the code; told apart by
	// their order and by their own return instruction. Fusion Fix
	// CameraContracts.ixx lists the same four with the same returns.
	//   (viewport, viewActor, FVector* origin, FRotator* rotation, float fov)                      ret 14h
	SceneNodeFov,              // 0x005ACB60 / 0x00851160
	//   (..., float fov, float secondaryFov)                                                       ret 18h
	SceneNodeFov2,             // 0x005ACDA0 / 0x008513A0
	//   (..., float fov, float secondaryFov, float nearPlane, float farPlane)                      ret 20h
	SceneNodeFov2NearFar,      // 0x005ACFE0 / 0x008515E0
	//   (..., float fov, float nearPlane, float farPlane)                                          ret 1Ch
	SceneNodeFovNearFar,       // 0x005AD210 / 0x00851810

	// The renderer's per-view steps (Fusion Fix Splitscreen.ixx `renderView`,
	// `prepareView`, `viewPoolReset`; the patterns are unique in both
	// executables). Reconnaissance taps only so far.
	//   Renders one view: thiscall, the renderer in ecx, the view's
	//   parameters at ecx+20FCh, its index at parameters+26Ch.
	RenderView,                // 0x016DBA90 / 0x0195B6D0
	//   Inside the function that prepares a view, right after the new view's
	//   index (from [edi]) is stored: esi -> the render context pointer.
	PrepareViewIndexSet,       // 0x0174B486 / 0x019C4E46
	//   Resets the render context's view pool once a frame: ecx = context.
	ViewPoolReset,             // 0x0175D520 / 0x019D6A90

	Count
};

constexpr UInt32 kSiteCount = static_cast<UInt32>(Site::Count);

// The entry the four scene constructors share, and the game's own bytes of
// it: push ebp; mov ebp, esp; push -1. Five bytes, nothing relative.
constexpr UInt32 kSceneNodeEntryLength = 5;
inline constexpr UInt8 kSceneNodeEntry[kSceneNodeEntryLength] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};

#define BLVR_SCENE_NODE_PATTERN \
	"68 ? ? ? ? 64 A1 00 00 00 00 50 83 EC 10 56 57 A1 ? ? ? ? 33 C5 50 8D 45 F4 64 A3 00 00 00 00 " \
	"8B F1 89 75 F0 8B 45 08 50 E8 ? ? ? ? C7 45 FC 00 00 00 00 8B 45 10"

inline constexpr SiteSpec kSites[kSiteCount] = {
	{"GetEngine", "83 3D ? ? ? ? 00 75 09 A1 ? ? ? ? 85 C0 75 05 A1 ? ? ? ? C3", 0, 1, 0, nullptr, 0},
	{"SceneNodeFov", BLVR_SCENE_NODE_PATTERN, -5, 4, 0, "C2 14 00", 568},
	{"SceneNodeFov2", BLVR_SCENE_NODE_PATTERN, -5, 4, 1, "C2 18 00", 560},
	{"SceneNodeFov2NearFar", BLVR_SCENE_NODE_PATTERN, -5, 4, 2, "C2 20 00", 554},
	{"SceneNodeFovNearFar", BLVR_SCENE_NODE_PATTERN, -5, 4, 3, "C2 1C 00", 562},
	{"RenderView",
	 "55 8B EC 83 EC 08 A1 ? ? ? ? 33 C5 89 45 FC 57 8B F9 8B 87 FC 20 00 00 83 B8 6C 02 00 00 FF 0F 84", 0, 1, 0,
	 nullptr, 0},
	{"PrepareViewIndexSet", "8B 07 89 82 6C 02 00 00 8B 0E 8B 41 14 8A 90 E9 01 00 00", 8, 1, 0, nullptr, 0},
	{"ViewPoolReset", "33 C0 89 81 ? ? 00 00 89 41 1C 89 81 ? ? 00 00", 0, 1, 0, nullptr, 0},
};

// The instructions the reconnaissance taps displace at these sites: whole
// instructions, nothing relative (disassembly of both executables).
//   RenderView:          push ebp; mov ebp, esp; sub esp, 8
inline constexpr UInt8 kRenderViewEntry[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08};
//   PrepareViewIndexSet: mov ecx, [esi]; mov eax, [ecx+14h]
inline constexpr UInt8 kPrepareViewSite[5] = {0x8B, 0x0E, 0x8B, 0x41, 0x14};
//   ViewPoolReset:       xor eax, eax; mov [ecx+20D0h], eax   (the offset differs per executable)
constexpr UInt32 kViewPoolResetLength = 8;

#undef BLVR_SCENE_NODE_PATTERN

struct SiteTable {
	UInt32 address[kSiteCount] = {};
	UInt32 Get(Site site) const { return address[static_cast<UInt32>(site)]; }
	bool Has(Site site) const { return Get(site) != 0; }
};

}  // namespace blvr::game
