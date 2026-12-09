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
// The menu's cursor, floats in the viewport's pixels: the window procedure
// writes the system's cursor there on WM_MOUSEMOVE while the menus have the
// mouse (0x01AF55C0, case 200h), and the interface turns it into its stage's
// 1280x720 by the viewport's size (0x018F2040). Second source: the Fusion
// Fix's IsMenuCursor / Mouse comments. Not yet measured.
constexpr UInt32 kViewportCursorX = 0x3C;
constexpr UInt32 kViewportCursorY = 0x40;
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

// --- UWindowsViewport: input ---------------------------------------------------
// int CauseInputEvent(input, key, action, float delta, controller, ?):
// thiscall, the viewport's virtual +78h. Mouse look arrives through it as
// axis events (action 6) on the keys IK_MouseX and IK_MouseY, with the
// viewport's input object (+58h) (Fusion Fix Mouse.ixx; MEASURED: the camera
// probe sends exactly this and the camera turns, runs win-camera-probe).
constexpr UInt32 kViewportCauseInputEventSlot = 0x78 / 4;
constexpr UInt32 kViewportInput = 0x58;
constexpr int kKeyMouseX = 0xE4;
constexpr int kKeyMouseY = 0xE5;
constexpr int kInputActionAxis = 6;
// A key going down and up arrives the same way, as action 1 and action 5,
// with Windows' virtual-key code as the key (MEASURED: Enter and F9 posted to
// the game's window as WM_KEYDOWN / WM_KEYUP, run win-keys - 0Dh and 78h,
// action 1 then 5; 1 is also Unreal Engine 2's IST_Press, EInputAction).
constexpr int kInputActionPress = 1;
constexpr int kInputActionRelease = 5;

// --- The video options block (LeadVideoOptions) ----------------------------
// (ApplyOptions 0x0066FB10 reads the mode at [1Dh], the mode's width at
// [21h + mode] and height at [25h + mode], dwords, and copies 55h dwords;
// Fusion Fix Window.ixx: Size 154h, Mode 74h, Width 84h, Height 94h)
constexpr UInt32 kVideoOptionsSize = 0x154;
constexpr UInt32 kVideoOptionsMode = 0x74;       // 0 windowed, 1 exclusive fullscreen, 2 borderless
constexpr UInt32 kVideoOptionsWidth = 0x84;      // + 4 * mode
constexpr UInt32 kVideoOptionsHeight = 0x94;     // + 4 * mode
// The reader of videoSettings.ini (0x0066DF40) stores "AmbientOcclusionStyle"
// at dword 48h and "AntialiasingStrategy" at dword 52h of the block (read in
// the decompile, at 0x0066E86A and 0x0066E905); MEASURED: three runs with
// those two settings changed differ in the block at exactly these two places
// (runs win-gpu-aa5-ao0, win-gpu-aa0-ao23, win-gpu-aa1-ao0, 2026-11-27).
constexpr UInt32 kVideoOptionsAmbientOcclusion = 0x120;
constexpr UInt32 kVideoOptionsAntialiasing = 0x148;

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
// The actor's node in the renderer's scene (an l3d node). READ: 0x00A2F937
// (HideActorForViewport), 0x00A69356 (the function that hides a section of
// the actor's mesh), 0x00A37A4F (the actor's "hidden" worked out for it).
constexpr UInt32 kActorRenderNode = 0x30C;
// In that node, the viewports it is not drawn for: the array's data and its
// count, each entry a viewport's key (kSpecificsKey). READ: 0x00A2F883
// (written, through 0x00A2F5B0 and 0x00A2EAF0), 0x01745796 and 0x017457AC
// (the renderer's gather reads the count and the data). MEASURED: run
// win-chasm-mission - after a hide the count is 1 and the entry the key.
constexpr UInt32 kNodeHiddenFor = 0x104;
constexpr UInt32 kNodeHiddenForCount = 0x108;
// UViewport: its "specifics" for the renderer, and in them the viewport's
// key in such lists (its own post-processing options object, made with the
// specifics at 0x00A2F600). READ: 0x00A2F953 (add eax, 538h), 0x00666366;
// 0x00A2F87F (specifics+4), 0x00A2F6AC (where it is stored).
constexpr UInt32 kViewportSpecifics = 0x538;
constexpr UInt32 kSpecificsKey = 0x4;
// What a pawn carries that is drawn with it, as the game's own switch to a
// first-person actor walks it (0x00DA6B10 / 0x0103C570; the offsets are the
// same in both executables). READ, 2026-12-02, the disassembly of both:
//   the pawn's inventory:            0x00DA6BCF  mov ecx, [edi+1410h]
//   its three weapons:               0x00D9FEE8  add ecx, 50h; three pointers
//   a weapon's attachments:          0x00DA6C56  [edi+768h] the count, +764h the data
//   its equipment, an array:         0x00D9FD01 / 0x00D9FD10  +3Ch the count, +38h the data
//   an item's kind, a byte:          0x00D9FD22  movzx ecx, byte [eax+28h]
//   an item's actors, an array:      0x00D9FD42 / 0x00D9FD47  +30h the count, +2Ch the data
// The kinds whose actors the game takes: the byte table at 0x00D9FDD0 /
// 0x01035830 (vr/FigureHide.h, EquipmentWorn). MEASURED (run
// win-chasm-mission of 18:36, 2026-12-02): the 28 objects found this way
// are three ABasicWeapon, their AWeaponUpgrade and the gadgets on the belt
// (AGI_Proximity_Shocker_Mine, AGI_Grenade_Flashbang ...), and hidden with
// the pawn they are gone from the eyes' pictures.
constexpr UInt32 kPawnInventory = 0x1410;
constexpr UInt32 kInventoryWeapons = 0x50;
constexpr UInt32 kInventoryWeaponCount = 3;
constexpr UInt32 kWeaponAttachments = 0x764;     // the data; the count 4 on
constexpr UInt32 kInventoryItems = 0x38;         // the data; the count 4 on
constexpr UInt32 kItemKind = 0x28;
constexpr UInt32 kItemActors = 0x2C;             // the data; the count 4 on

// --- What the figure is doing: its state machines -----------------------------
// READ in the disassembly and Ghidra's decompiles of the DirectX 11
// executable, 2026-12-04. The player's pawn has three state machines
// (UStateMachine, vtable 0x02A12E94), made in 0x00D9F100 (a loop of three
// that sets each one's +5Ch to its number), at +16E0h, +16E4h, +16E8h. A
// machine's current state is its +28h, set by the change of state 0x00E9F8F0
// (which then copies the state's name from its +20h to the machine's +34h);
// it counts only while bit 0 of the machine's +58h is set. Read so by
// GetLayerState 0x00D311A0 (pattern 55 8B EC 8B 45 08 8B 84 81 E0 16 00 00 85
// C0 74 ? F6 40 58 01 74 ? 8B 40 28 5D C2 04 00, once in each executable:
// 0x00D311A0 / 0x00FC6DA0), by the dispatch of events to the three states
// 0x00D873F0, and by 0x01542572, which compares layer 0's state's name with
// CoverNavStartState. Each state is an object of a class derived from
// UEPLPlayerState (vr/FigureMove.h). MEASURED (runs win-chasm-moves of
// 2026-12-04, 11:43 and 11:53, the DirectX 11 executable): read so, machine
// 0 is in UMovementState in the mission and UCustomInteractionState on its
// way in, machine 1 in UIdleLayerState or UInstantAttachState, machine 2 in
// none; all of them in none while a loading screen stands. Not seen yet: a
// state of cover, of hand to hand, of climbing.
constexpr UInt32 kPawnStateMachines = 0x16E0;
constexpr UInt32 kPawnStateMachineCount = 3;
constexpr UInt32 kMachineState = 0x28;
constexpr UInt32 kMachineFlags = 0x58;
constexpr UInt32 kMachineStateValid = 1;   // bit 0 of the flags

// --- The weapon in the hand --------------------------------------------------
// READ in the disassembly and Ghidra's decompiles, 2026-12-02. MEASURED with
// [Debug] WeaponLog (runs win-chasm-weapon-hand, 2026-12-02, the DirectX 11
// executable): the pawn's item in the hand is an ABasicWeapon and the one in
// the inventory's slot 2, with both chosen-slot bytes 2; its model hangs in
// mode 1 on a model that is the one found the same way from the pawn, at
// bone 29 with the offset (6.07 -2.87 -0.10) - the other two weapons at bones
// 55 and 60; the address of that offset is what AttachedRoot is handed for
// it. The draw type and the base are in the log only (2 and none for the
// three weapons, 8 for what is on them). Not checked in the DirectX 9
// executable.
// The item in the pawn's hand: set in 0x00DAA800(pawn; add, item), cleared
// there and in 0x00CBF190.
constexpr UInt32 kPawnItemInHand = 0x4B8;
// The inventory's chosen slot, a byte, counted from 1, and a second beside it
// (0x00D34450, 0x00DB5430).
constexpr UInt32 kInventorySelected = 0x32;
constexpr UInt32 kActorDrawType = 0x30;          // a byte
constexpr UInt32 kActorBase = 0x168;             // SetBase, 0x0091F320
// The actor's animation model (CSCAnimModel, vtable 0x029F7ED4): the actor's
// +1F0h is an object whose +C0h is the model. Its evaluation (0x00967B60)
// writes the actor's place and direction from bone 0 of the model's bones in
// the world (+AC8h; 30h a bone: quaternion +0, place +10h, scale +1Ch) while
// the model hangs on another (its +AF8h: mode +28h, 1 for attached; the
// parent's model +2Ch; the bone's index in it +30h; an offset of three floats
// +34h, whose address the game hands to AttachedRoot - game/Sites.h).
constexpr UInt32 kActorAnim = 0x1F0;
constexpr UInt32 kAnimModel = 0xC0;
constexpr UInt32 kModelAttach = 0xAF8;
constexpr UInt32 kAttachMode = 0x28;
constexpr UInt32 kAttachParent = 0x2C;
constexpr UInt32 kAttachBone = 0x30;
constexpr UInt32 kAttachOffset = 0x34;

// --- The bones of an animation model ------------------------------------------
// READ in the decompiles of the DirectX 11 executable, 2026-12-04:
// - The bones in the world: the model's +AC8h points to an array of them,
//   30h a bone - a quaternion x, y, z, w +0, a place +10h, a scale x, y, z
//   +1Ch, +20h, +24h - allocated for the model's bone count (its +1Ch) by
//   its constructor 0x01CE7C30; 0x01CDD6E0 and 0x01CE9410 give bone i as
//   +AC8h's array + i * 30h. (+AC4h is a second array of the same shape, a
//   cache of single bones the attached models ask for while the animations
//   are worked out: 0x01D21CA0, 0x01CE04A0.) The model's +16h bit 7 says the
//   array is worked out for this frame (game/Sites.h, AnimWorldPose); the
//   game's copy for a skinned mesh's draw (0x00A358F0) takes scale,
//   quaternion and place from it, and the render thread makes the skinning
//   matrices from those, the scale among them (0x016131D0).
// - The skeleton: the model's +28h. Its bone count a byte +0, an array of
//   its bones +8 (pointers), the table of the bones of common use +18h
//   (shorts: slot 7 the left hand, 10 the right, 12 the head, by the slots'
//   names at 0x03106BB0). A bone: its name +94h (64 characters, ASCII), its
//   parent's index +D6h (a short, -1 for the root). Read so by the
//   skeleton's serializer 0x01CEEF60, the bone's factory 0x01CF0BD0 and
//   0x01CDFC00, which works the world out from them.
// MEASURED (run win-chasm-bones of 2026-12-04 12:50, the DirectX 11
// executable, third person): the figure's skeleton reads as 162 bones (the
// model's +1Ch says 162 too) with names and parents of a human - Root, Hips,
// Spine to Spine2, Neck, Head (6), the arms, five fingers of three bones a
// hand, the legs, 75 bones under the head (the face, the eyes, the
// goggles, 54). Slot 12 of the bones of common use is bone 6, "Head". The
// weapon in the hand hangs on bone 29, RightHand, the others on 55 and 60,
// InventoryTwoH and InventoryOther3 - the bones the weapons' attach records
// named in runs win-chasm-weapon-hand. The scale 0 written into the head and
// the bones under it after AnimWorldPose for 30 s: the figure was drawn
// without its head in every capture of those seconds, with it before and
// after (docs/status.md, "Sam's body").
// The pawn an animation model moves (READ: 0x009B0980 reads it at +BC8h and
// hands it to its physics), the pawn's velocity (+19Ch, the three writes of
// 0x009B2A60; physWalking 0x006268F0 sweeps by it), and the move the
// controller's MoveDirection (0x00E71240) took from the stick: a direction
// of two floats at +578h and the stick's share at +584h (READ by the
// subagent's disassembly of 0x00E71240, 2026-12-04; the plugin's
// MoveDirection hook, vr/GazeHooks.cpp). MEASURED: docs/status.md, "Sam's
// body".
// The guards and how to knock one out. READ, 2026-12-04, the DirectX 11
// executable (a subagent's decompiles, scratch ko-re):
// - The level: the engine's +194h (UGameEngine's vtable +114h, 0x0053A180,
//   mov eax, [ecx+194h]); its actors +28h (an array, entries may be null),
//   their count +2Ch (the job NpcEnableAll 0x01301A40; every actor has its
//   level at +148h, 0x00F35FA0).
// - An NPC: the actor's +5Ch has 04000000h (the job ZoneGetNPCCount
//   0x00F35FA0 counts by exactly this; the second source, the class: AEAIPawn).
// - Down: +60h has 800h (dead or knocked out; IsDead, vtable +330h,
//   0x00B8B300); +374h has 200000h (unconscious, set by non-lethal damage,
//   0x00BFD230).
// - Kill: the pawn's vtable +618h (AEPawn::Kill 0x00CAAF10, AEAIPawn
//   inherits it), thiscall (victim; killer, damage class, details*, source,
//   reaction, flag 8, flag 100h), ret 1Ch: damage 99999 of that class with
//   those details, through the victim's TakeDamage. The game's own
//   non-lethal takedowns end in it with class 3 (UStealthKillState
//   0x0153BF20; UHumanShieldBagAndTagState 0x015D3F80 with details 113h).
// MEASURED: docs/status.md, "Sam's body".
constexpr UInt32 kEngineLevel = 0x194;
constexpr UInt32 kLevelActors = 0x28;
constexpr UInt32 kLevelActorCount = 0x2C;
constexpr UInt32 kActorFlags = 0x5C;
constexpr UInt32 kActorIsNpc = 0x04000000;
constexpr UInt32 kActorDeadFlags = 0x60;
constexpr UInt32 kActorDead = 0x800;
constexpr UInt32 kPawnStateFlags = 0x374;
constexpr UInt32 kPawnUnconscious = 0x200000;
constexpr UInt32 kPawnKillSlot = 0x618;
constexpr UInt32 kDamageTakedown = 3;
// The kind of takedown a pawn went down by, a byte: 3 in the open (4 moving,
// 5 from cover). READ 2026-12-09: UHumanShieldBagAndTagState 0x015D3F80
// writes 3 before its Kill; the takedown's own details 0x0153BE10 write it
// from the state's flags; the guard's last words 0x00C1F810 read it.
constexpr UInt32 kPawnTakedownKind = 0x506;
constexpr UInt8 kTakedownOpen = 3;

// The pawn's cover: its cover object (+93Ch, handed to CoverSearch), and the
// flags word whose bit 7 says a probe found cover to take (+944h). READ:
// game/Sites.h, CoverSearch.
constexpr UInt32 kPawnCover = 0x93C;
// The pawn's stance, a word: 1 crouched. READ: the pawn's virtual +53Ch
// (AEPlayerPawn's vtable 0x02AD1BCC, entry 0x00BA3E20) is "+B24h == 1", and
// it is what the scripts' sequence job PlayerIsInCrouch asks (its update
// 0x015EC4F0 calls it on its player's pawn and goes out by the answer).
// MEASURED (runs win-chasm-crouch of 2026-12-05 20:21 and 20:41, the log's
// "Crouch:" lines against the left stick's press and Sam's eyes): 1 from the
// mission's entry (crouched), 0 at the press that stands him up, 1 at the one
// that crouches him.
constexpr UInt32 kPawnStance = 0xB24;
constexpr UInt32 kPawnCoverFlags = 0x944;
constexpr UInt32 kCoverFound = 0x80;
constexpr UInt32 kModelPawn = 0xBC8;
constexpr UInt32 kPawnVelocity = 0x19C;            // FVector
constexpr UInt32 kControllerMoveDirection = 0x578;  // two floats
constexpr UInt32 kControllerMoveShare = 0x584;      // a float
constexpr UInt32 kModelFlags = 0x16;             // a byte
constexpr UInt8 kModelWorldDone = 0x80;          // its bit 7
constexpr UInt32 kModelBoneCount = 0x1C;
constexpr UInt32 kModelSkeleton = 0x28;
constexpr UInt32 kModelWorldBones = 0xAC8;
constexpr UInt32 kWorldBoneSize = 0x30;
constexpr UInt32 kWorldBoneScale = 0x1C;         // three floats
constexpr UInt32 kSkeletonBoneCount = 0x0;       // a byte
constexpr UInt32 kSkeletonBones = 0x8;
constexpr UInt32 kSkeletonCommonBones = 0x18;
constexpr UInt32 kCommonBoneHead = 12;
constexpr UInt32 kBoneName = 0x94;
constexpr UInt32 kBoneNameLength = 64;
constexpr UInt32 kBoneParent = 0xD6;             // a short

// --- A weapon's ammunition ---------------------------------------------------
// A weapon keeps its rounds in an object of its own, its ammunition holder
// (class UWeaponFiringComponent): for each kind of ammunition it can take an
// entry of three words - the kind's key, the rounds in the magazine, the
// rounds in reserve - and which kind is loaded. The game finds the loaded
// kind's entry by its key.
// READ in the disassembly of the DirectX 11 executable, 2026-12-03; the
// functions agree on every offset:
//   0x00E005F0  (holder) the rounds in the gun: the entry's +4, one more
//               while the holder's flag bit 5 is set
//   0x00E07F80  (weapon) the rounds in reserve: the entry's +8
//   0x00E00640  (holder; n, unclamped) sets the entry's +4, clamped to the
//               clip size (game/Sites.h, ClipSize) unless told not to
//   0x00E0B930  (holder; n, unclamped) sets the entry's +8, clamped to the
//               clip size times 0x00E00260's count
//   0x00E111D0, 0x00E11190  (weapon; n) what the scripted job
//               UEPLSEQJobWeaponSetAmmo (0x015ECAA0) does with its
//               parameters "AmmoInClip" and "AmmoInInventory": they call
//               the two setters on the weapon's +748h
//   0x00DFF580  (holder) infinite ammunition: the console's INFAMMO
//               (0x00D062E8) toggles the bit it reads
// Blacklist_game.exe: the getters' first 33 bytes match once there each
// (0x01095F30, 0x0109D8C0), with the same offsets.
// MEASURED (run chasm-linux-ammo of 15:41, 2026-12-03, object dumps): the
// weapon's +748h held a pointer; memory that lay after the weapon held
// {0x128BE, 12, 23} - three words like an entry - and went 12, 9, 7 over
// five shots and 12, 18 with the reload. MEASURED through this path (run
// chasm-linux-game-ammo of 17:28, vr/GameAmmo.h): the pistol in the hand
// (class ABasicWeapon), its holder of class UWeaponFiringComponent whose +28h
// is the weapon, the entry 12 and 23 with bit 5 set at the mission's start,
// one round less with each of five shots (11 to 7, the bit kept), and 12
// and 18 with the bit after the game's reload of 7.
constexpr UInt32 kWeaponAmmo = 0x748;       // the weapon -> its ammunition holder
// The holder -> its weapon. Read as the weapon by the clip size (its
// upgrades +764h/+768h, its owner +8Ch) and by 0x00DFF580.
constexpr UInt32 kAmmoWeapon = 0x28;
constexpr UInt32 kAmmoLoaded = 0xE0;        // the holder -> the loaded kind
constexpr UInt32 kAmmoKindKey = 0x28;       // the kind -> its key
constexpr UInt32 kAmmoEntries = 0x154;      // the holder -> its entries
constexpr UInt32 kAmmoEntryCount = 0x158;   // and how many there are
constexpr UInt32 kAmmoEntrySize = 0xC;
constexpr UInt32 kAmmoEntryMagazine = 0x4;
constexpr UInt32 kAmmoEntryReserve = 0x8;
// The holder's flags. Bit 5 counts one round more in the gun (0x00E005F0):
// the round in the chamber beyond the magazine. READ: a shot (0x00E0ABE0)
// takes a round from the entry while it has one, else clears the bit; the
// reload (0x00E374F0) sets it when rounds are left in the gun - not for the
// weapon kinds 4, 0Ah, 0Ch (the holder's +2Ch at +39h), a flag of the
// weapon's (+2Ch at +2Ch, bit 7) or the game modes 6 to 10 (0x008B5E60) -
// and tops the entry up from the reserve (0x00E15030); 0x00E09400 sets it
// after filling the entry to the clip size, 0x00E097A0 clears it. MEASURED
// (run chasm-linux-game-ammo of 17:28): set with a full magazine at the
// mission's start, kept over five shots, set after the reload of 7.
constexpr UInt32 kAmmoFlags = 0x140;
constexpr UInt32 kAmmoFlagChambered = 0x20;
// How the weapon fires. The holder's current fire mode, a byte: 1 a round a
// pull, 2 on while the trigger is held, 3 a burst (its size the data's +A8h,
// 0x00E00740) - READ: the getter 0x00E00210 (it answers the data's +41h
// instead in a case not identified), StartFire 0x00E566D0 fires one round at
// once in mode 1, the weapon's tick 0x00E563A0 fires on every so often while
// the firing bit stays set; the setup 0x00E092D0 takes the data's first mode
// (+3Eh; the modes it has are +3Eh..+40h, 0x00DE6290), 2 if none. The time
// between rounds is the data's +A4h, a float in seconds, against the
// holder's +170h (both functions). MEASURED (run win-chasm-weapons of
// 2026-12-04, 09:56): a press of 80 ms fired two rounds of the long gun once
// in three - it fires on while held.
constexpr UInt32 kAmmoData = 0x2C;           // the holder -> its weapon's data
constexpr UInt32 kAmmoFireMode = 0x1E4;      // a byte
constexpr UInt32 kAmmoDataShotTime = 0xA4;   // a float, seconds

// --- The player controller's view direction ---------------------------------
// Where the player's look input ends up, engine units (65536 to the turn).
// MEASURED with the camera probe (run win-camera-probe, 2026-11-27, the
// Paladin): look input on the horizontal axis alone moved +5DCh from -207 to
// 17198 and the actor's yaw (+ACh) with it, to the same value; on the
// vertical axis alone it moved +5D8h from 0 to -15310 and the actor's pitch
// (+A8h) to -15320. A positive vertical input looks down.
// Second source: the run win-head-aim - written at a tick's start they stay
// what was written and the controller's rotation follows (docs/engine.md).
constexpr UInt32 kControllerViewPitch = 0x5D8;
// What the camera's aim trace of a tick struck (game/Sites.h, AimTrace): one
// of five records of 48h bytes each in the camera's ACTOR (the camera
// object's owner, its +1Ch), this one the thing a shot would strike. +4: the
// actor struck, null for nothing; +8: where (FVector). The game's aim point
// is that place when the actor is set (0x00D685A0, a function of the
// camera's actor, reads +670h and +674h). Read in the decompiles of
// 0x00D81180 (which fills the records from the line check's result) and
// 0x00D8EF50.
constexpr UInt32 kCameraActorAimHit = 0x66C;
constexpr UInt32 kAimHitActor = 0x4;
constexpr UInt32 kAimHitLocation = 0x8;
constexpr UInt32 kControllerViewYaw = 0x5DC;
// They are the game's OUTPUT, not where it keeps the direction: written at a
// tick's start they are back at the game's own values a tick later and the
// camera does not follow (run win-head-aim of 19:57, 2026-11-27).

// --- The camera ---------------------------------------------------------------
// What GetActorCamera (controller +6A4h) returns is the camera's ACTOR - it
// has an actor's place and direction at +9Ch and +A8h - and not the camera
// object the Fusion Fix calls CameraImpl. An earlier reading took one for
// the other. The actor holds the camera object at +61Ch, and the object
// names the actor as its owner at +1Ch (MEASURED: the camera probe looks for
// exactly that pair, run win-camera-probe of 20:01; Fusion Fix Camera.ixx
// reads the owner at camera +1Ch and compares it with GetActorCamera's
// answer).
constexpr UInt32 kCameraActorObject = 0x61C;
constexpr UInt32 kCameraOwner = 0x1C;
constexpr UInt32 kCameraObjectSize = 0x153C;     // as far as BlacklistVR reads it
// In the camera object, engine units.
//   +1530h  the camera's rotation - pitch, yaw, roll. This is where the game
//           KEEPS the direction: each tick's update starts from it (0x00DAE270
//           copies it to +6Ch), adds the look input and writes it back
//           (0x00D6D810: +1530h = +6Ch, before the sway is added). The game's
//           logic reads it through CameraRotation (game/Sites.h).
//   +6Ch    the rotation the update works on; after the update it holds the
//           sway too (-218 for a heading of -207 at rest) and is what the
//           later steps of the update read.
//   +84h    last tick's +1530h, kept for the camera's turning speed
//           (0x00D2B520). An earlier reading took +84h / +88h for the
//           direction itself; written at a tick's start they are overwritten.
//   +E0h    the camera's place, three floats; +1524h a copy the update makes.
// Read in the decompiles named; MEASURED with the access watch (runs
// win-watch-yaw, win-watch-1534, win-watch-camera-70, win-watch-E0,
// win-watch-camera-1524 of 2026-11-27: who writes and reads each, in a
// tick's order) and with the camera probe (run win-camera-probe: look input
// moved +84h / +88h, a tick behind).
//   +BD8h   the camera's AIM rotation - pitch, yaw, roll: what the game aims
//           by. The camera's update writes it (0x00D4D585, in the step called
//           at 0x00DB19D5) and reads it on in the same tick; the game's logic
//           reads it some four times a tick (0x00D139F6, called from
//           0x0143DB22) and, when the player fires, for as long as the figure
//           turns (0x00D68627 and 0x00D689A7, for 23 ticks). MEASURED: the
//           access watch in a mission (run win-shot-watch2 of 08:56); the
//           object dumps (tools/objscan.py, run win-shot-dump: the camera's
//           own heading stands at +BDCh while actor, controller and view
//           rotation hold the gaze); and the shot itself - with the gaze put
//           here the figure turns to 13105 for a gaze of 13116 and the bullet
//           strikes in the picture's middle, without it the figure turns to
//           the camera's own 17661 (runs win-shot-aimrot, win-shot-controller).
constexpr UInt32 kCameraAimRotation = 0xBD8;
// +BC0h..:  the reticle's place as a fraction of the viewport (FVector; from
//           the camera mode's virtual +58h), and at +BCCh the same in the
//           viewport's pixels (x and y; 0x00D4D3B0 writes both). The aim
//           rotation is the working rotation turned to where that point of
//           the picture lies (0x00D4D540 -> 0x00D4CE90). Read in the
//           decompiles. MEASURED: the camera's own aim lies 870 units above
//           its view while the player aims (run win-shot-near-skip1), and
//           the reticle is drawn that far above the stage's middle (run
//           win-sights-right).
constexpr UInt32 kCameraReticleFraction = 0xBC0;
constexpr UInt32 kCameraReticlePixels = 0xBCC;
constexpr UInt32 kCameraRotation = 0x1530;
constexpr UInt32 kCameraWorkingRotation = 0x6C;
constexpr UInt32 kCameraLocation = 0xE0;
//   +470h   the player's look input of the tick, two floats: sideways, then up
//           and down. The camera's look update fills them from the input's
//           axes and shapes them (0x00D8E190: zeroed, then 0x00D0F190(&+470h,
//           &+474h)); CameraLook hands them to the camera mode, which turns
//           the rotation at +6Ch by them (game/Sites.h). Read in both
//           decompiles. MEASURED for the mouse (runs win-pitch-held,
//           win-pitch-free of 23:20): with +474h set to zero where CameraLook
//           begins, 150 units of the mouse's vertical axis leave the camera's
//           pitch at 0; without, they take it to -4313. MEASURED for a
//           stick with the harness's stand-in pad (runs win-pad-sticks-pitch1
//           and -pitch0 of 2026-11-28): the right stick takes the pitch to
//           12741 and -15471, and leaves it at 0 with +474h zeroed. (The
//           probe's stick - JoyAxis, key E9h, a second - moved the pitch in
//           neither of the earlier runs; why is not known.)
constexpr UInt32 kCameraLookInput = 0x470;

// What the game's camera is doing: the camera object holds a state at +2Ch
// with a kind at +8 and a mode at +Ch (READ: Fusion Fix Camera.ixx, `entity =
// *(camera + 0x2C)`, `kind = *(entity + 8)`, `mode = *(entity + 12)`, and
// CameraFrame.ixx, which takes kind 2 with one of a list of modes as the
// camera of the figure's own movement and kind 8 or the modes 248 to 250 as a
// film's). MEASURED (runs win-closer-state of 2026-11-29, 18:48 and 18:56,
// the log's "Camera:" lines against the stand-in pad's script):
//   kind 8, mode 249  the mission's entry over the fence, a shot the game
//                     directs (the controller's camera flag is NOT set in it)
//   kind 4, mode 0    between any two others, 0.02 to 0.3 s - and after the
//                     entry it stays, the camera at rest behind the figure,
//                     until the stick is pushed (21 s)
//   kind 2, mode 10   standing and walking; it begins with the stick's push
//   kind 2, mode 11   aiming; it begins and ends with the left trigger
//   kind 3, mode 384  while a menu covers the game
// The other modes of Fusion Fix's list were not met.
constexpr UInt32 kCameraState = 0x2C;
constexpr UInt32 kCameraStateKind = 0x8;
constexpr UInt32 kCameraStateMode = 0xC;
// A state of kind 4 is a blend from one state to the next
// (CameraEntity_Blender: RTTI, vtable 0x02AE6BCC; its constructor 0x00D71910
// writes the kind 4 and, for a blend of no length, 1.0 to both the progress
// and the share). The camera's update (0x00DC2090) asks a state whether it is
// done (its virtual +10h, 0x00D0ED50 for the blend: progress >= 0.999, the
// constant at 0x0298A170) and then swaps it for its virtual +14h's answer
// (0x00D71D90: the state it blends to). READ in those decompiles, which agree
// with each other; not yet measured.
constexpr UInt32 kBlendTo = 0x2C8;        // the state it blends to
constexpr UInt32 kBlendProgress = 0x2D0;  // 0..1, done at 0.999
constexpr UInt32 kBlendWeight = 0x2D4;    // the share of the way the look takes (0x00D42010)

// The controller's camera flags: bit 2 is set while the game directs the
// camera itself - a film, a scripted shot (Fusion Fix Camera.ixx: `cinematic
// = ... || (*(controller + 0x3A4) & 4)`; UNVERIFIED in a run).
constexpr UInt32 kControllerCameraFlags = 0x3A4;
inline bool InCinematic(UInt32 cameraFlags) { return (cameraFlags & 4) != 0; }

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
