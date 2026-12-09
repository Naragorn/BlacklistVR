//! `blvr_chasm.dll`: BlacklistVR's link to the Chasms VR Framework's runtime (RustVR).
//!
//! The plugin is C++; the framework's adapter SDK is Rust. This is the SDK behind a C interface
//! small enough to keep in step by hand (`src/vr/ChasmLink.h` in the plugin declares the same
//! structures; both sides check their sizes). It only passes things on:
//!
//! * the runtime's frame (the headset's pose, the eyes, their fields of view) goes to the plugin
//!   as the protocol has it: tracking space, left-handed, metres;
//! * the plugin's eye pictures go into the runtime's shared textures - the plugin copies, on the
//!   game's own device, into the textures [`blvr_chasm_begin`] names;
//! * what the plugin says about the game ([`State`]) and about a picture ([`Submit`]) is written
//!   as the protocol's `GameState` and `SlotInfo`;
//! * what the player's hands ask for ([`Hands`]: the sticks, the actions, the gun's line) goes
//!   to the plugin as the runtime's frame has it. Which of the game's keys an action is, is the
//!   plugin's to say;
//! * the gun the plugin asks for is registered as an object of the runtime's world (`gun.rs`),
//!   with the game's ammunition where the plugin reads it, and its state - in which hand, how many
//!   shots - goes back to the plugin.
//!
//! Where the view stands in the game's world is the plugin's own doing (its view base and its
//! recenter reference), so the mapping it reports is the one it applied, written here directly and
//! not through the SDK's `TrackingMapper`.
//!
//! Every call comes from the plugin under its own lock, one at a time.

use std::ffi::{CStr, c_char, c_void};
use std::sync::Mutex;
use std::time::{Duration, Instant};

use bytemuck::Zeroable;
use rustvr_adapter::{Adapter, AdapterConfig};
use rustvr_gpu::Gpu;
use rustvr_protocol::link::Link;
use rustvr_protocol::{
    DEFAULT_MAPPING, Fov, GameState, ObjectStates, Pose, RtFrame, SlotInfo, SlotMap, TargetRequest, TrackingControl,
    TrackingState, set_name,
};
use windows::Win32::Graphics::Direct3D11::ID3D11Device;
use windows::core::Interface;

mod gun;
mod log;

pub use gun::{GUN_NONE, GUN_PISTOL, GUN_RIFLE, GunState};
use gun::{Fire, GUNS, GameAmmo, GunMemory, Write, Written};

/// Changes whenever a structure or a function below does: the plugin refuses another.
pub const ABI: u32 = 11;

/// The runtime's frame, as [`blvr_chasm_frame`] gives it.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Frame {
    pub frame_index: u64,
    /// `RT_*` of the protocol.
    pub flags: u32,
    pub dt: f32,
    pub refresh_hz: f32,
    /// The runtime has acknowledged this adapter: pictures can be handed over.
    pub connected: u32,
    pub eye_size: [u32; 2],
    pub hmd: Pose,
    pub eyes: [Pose; 2],
    pub fov: [Fov; 2],
    pub tracking: TrackingControl,
}

/// What the player's hands ask for in a frame: the protocol's `Intents`, the parts a game without
/// objects of its own in the runtime goes by.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Hands {
    /// The frame these are of.
    pub frame_index: u64,
    /// A bit per `Action` of the protocol: held now.
    pub held: u64,
    /// `INT_*` of the protocol.
    pub flags: u32,
    /// The firing hand's trigger, 0..1.
    pub fire: f32,
    /// The moving stick: x to the right, y forward, by where the head looks.
    pub move_xy: [f32; 2],
    /// The laser on the game's menu panel, 0..1 from its upper left corner, while `INT_CURSOR`.
    pub cursor_uv: [f32; 2],
    /// Scrolling the game's menu: notches a second, up positive.
    pub scroll: f32,
    /// The game's aim zoom the runtime went by.
    pub zoom: f32,
    /// Where shots start and the way they go, tracking space.
    pub sight_origin: [f32; 3],
    pub aim_dir: [f32; 3],
    pub muzzle: [f32; 3],
    /// How far the player ducks for real while their duck crouches the game: metres under their
    /// upright height, 0 otherwise (the protocol's `Intents::crouch`).
    pub duck: f32,
    /// The gun in the hand: weapon space -> tracking space.
    pub weapon_to_tracking: [f32; 16],
    /// Per `Action`: one more for every press (wraps).
    pub presses: [u16; 64],
}

/// The player's whole body as the runtime solved it from the head and the hands: the protocol's
/// `RtBody` without the fingers - 22 joints, each its canonical frame's place and turn in tracking
/// space (the protocol's world.rs, "Body": `rot * Y` along the bone).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Body {
    pub frame_index: u64,
    /// `BODY_*` of the protocol.
    pub flags: u32,
    /// `BODYVIS_*` of the protocol: how much of it the runtime draws.
    pub visibility: u32,
    /// The player's standing eye height, metres, and the scale the runtime fits its avatar with.
    pub eye_height: f32,
    pub scale: f32,
    pub joints: [Pose; rustvr_protocol::JOINT_COUNT],
    /// Each hand's fingers, left then right: how far each is closed (thumb, index, middle, ring,
    /// pinky; 0 open .. 1 closed) and how far they are spread.
    pub fingers: [rustvr_protocol::Fingers; 2],
}

pub fn body_of(rt: &rustvr_protocol::RtBody) -> Body {
    Body {
        frame_index: rt.frame_index,
        flags: rt.flags,
        visibility: rt.visibility,
        eye_height: rt.eye_height,
        scale: rt.scale,
        joints: rt.joints,
        fingers: rt.fingers,
    }
}

/// A piece of the game's interface picture the runtime shows on its own (the protocol's
/// `HudElement`, the parts the plugin sets): its role (`HUD_*`: at the gun, at the wrist, ...),
/// `HUDE_*` flags, the rectangle of the interface's texture (u0, v0, u1, v1; 0..1 from its upper
/// left corner), its scale and opacity (0: 1).
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct HudPiece {
    pub role: u32,
    pub flags: u32,
    pub uv: [f32; 4],
    pub scale: f32,
    pub opacity: f32,
}

/// The protocol's layout of the interface for the pieces the plugin gives; `flags` its `HUDL_*`.
pub fn hud_layout_of(flags: u32, pieces: &[HudPiece]) -> rustvr_protocol::HudLayout {
    let elements: Vec<rustvr_protocol::HudElement> = pieces
        .iter()
        .map(|p| {
            let mut e = rustvr_protocol::HudElement::new(p.role, p.uv);
            e.flags = p.flags;
            e.scale = p.scale;
            e.opacity = p.opacity;
            e
        })
        .collect();
    rustvr_protocol::HudLayout::new(flags, &elements)
}

/// The textures of the slot to render into: `ID3D11Texture2D` of the game's device, the runtime's
/// to keep. `hud` is null unless asked for ([`blvr_chasm_request`]).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Slot {
    pub eyes: [*mut c_void; 2],
    pub hud: *mut c_void,
    pub eye_w: u32,
    pub eye_h: u32,
    pub hud_w: u32,
    pub hud_h: u32,
    /// `DXGI_FORMAT` of the colour textures as created (a typeless one).
    pub format: u32,
    pub generation: u32,
}

/// What the pictures of a slot were rendered with.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Submit {
    pub frame_index: u64,
    /// `SLOT_*` of the protocol.
    pub flags: u32,
    pub hud_aspect: f32,
    pub eye_pose: [Pose; 2],
    pub fov: [Fov; 2],
    pub eye_map: [SlotMap; 2],
}

/// What the game is doing.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct State {
    /// `GS_*` of the protocol.
    pub flags: u32,
    pub eye_above_feet: f32,
    pub game_zoom: f32,
    pub _pad: u32,
    /// When the game's clock stood where `tracking` has the player; 0: now.
    pub time_qpc: i64,
    pub tracking: TrackingState,
}

const _: () = assert!(size_of::<Pose>() == 32 && size_of::<Fov>() == 16 && size_of::<SlotMap>() == 32);
const _: () = assert!(size_of::<TrackingControl>() == 32 && size_of::<TrackingState>() == 64);
const _: () = assert!(size_of::<Frame>() == 192 && size_of::<Submit>() == 176 && size_of::<State>() == 88);
const _: () = assert!(size_of::<Hands>() == 280);

/// The protocol's description of a slot from the plugin's.
pub fn slot_info_of(submit: &Submit) -> SlotInfo {
    let mut info = SlotInfo::zeroed();
    info.frame_index = submit.frame_index;
    info.flags = submit.flags;
    info.eye_pose = submit.eye_pose;
    info.fov = submit.fov;
    info.hud_aspect = submit.hud_aspect;
    info.eye_map = submit.eye_map;
    info
}

/// The protocol's game state from the plugin's: `into` keeps what it had otherwise.
pub fn fill_game_state(into: &mut GameState, state: &State, name: &str, request: TargetRequest, frame: u64, now_qpc: i64) {
    set_name(&mut into.name, name);
    into.request = request;
    into.flags = state.flags;
    into.frame = frame;
    into.time_qpc = if state.time_qpc != 0 { state.time_qpc } else { now_qpc };
    into.tracking = state.tracking;
    into.eye_above_feet = state.eye_above_feet;
    into.game_zoom = if state.game_zoom > 0.0 { state.game_zoom } else { 1.0 };
}

/// The plugin's frame from the protocol's.
pub fn frame_of(rt: &RtFrame, connected: bool) -> Frame {
    Frame {
        frame_index: rt.frame_index,
        flags: rt.flags,
        dt: rt.dt,
        refresh_hz: rt.refresh_hz,
        connected: connected as u32,
        eye_size: rt.eye_size,
        hmd: rt.hmd,
        eyes: rt.eyes,
        fov: rt.fov,
        tracking: rt.tracking,
    }
}

/// The plugin's account of the hands from the protocol's frame.
pub fn hands_of(rt: &RtFrame) -> Hands {
    let it = &rt.intents;
    Hands {
        frame_index: rt.frame_index,
        held: it.held,
        flags: it.flags,
        fire: it.fire,
        move_xy: it.move_xy,
        cursor_uv: it.cursor_uv,
        scroll: it.scroll,
        zoom: it.zoom,
        sight_origin: it.sight_origin,
        aim_dir: it.aim_dir,
        muzzle: it.muzzle,
        duck: it.crouch,
        weapon_to_tracking: it.weapon_to_tracking,
        presses: it.presses,
    }
}

struct Chasm {
    name: String,
    mapping: String,
    /// The plugin's own view of the shared memory: the runtime's frames before there is a device
    /// to open its textures on, and the game state at any time.
    link: Link,
    adapter: Option<Adapter>,
    request: TargetRequest,
    state: Box<GameState>,
    state_frame: u64,
    last_index: u64,
    /// The guns the plugin asks for (`GUN_*` bits), each one's own account ([`GUNS`]' order), and
    /// how many tables were written.
    gun_wanted: u32,
    guns: [GunSlot; 2],
    table_seq: u32,
    objects: Box<ObjectStates>,
    /// The interface in pieces the plugin asks for (`blvr_chasm_hud`), and what was last written
    /// for which connection of the runtime.
    hud_wanted: Option<(u32, Vec<HudPiece>)>,
    hud_written: Option<(u32, Vec<HudPiece>, u32)>,
    started: Instant,
}

/// One gun's account: what the runtime was last given and on which connection, how often it was
/// registered, the game's ammunition as the plugin last read it, and its last state, for a tick in
/// which it cannot be read.
#[derive(Default)]
struct GunSlot {
    written: Option<Written>,
    generation: u32,
    ammo: Option<GameAmmo>,
    /// How the game's weapon fires, as told, and as the runtime was last given it.
    fire: Option<Fire>,
    fire_written: Option<Fire>,
    memory: GunMemory,
}

// The link is shared memory read through atomics; the adapter's device is the game's, used where
// the game's render thread calls in. One call at a time (the mutex, and the plugin's own lock).
unsafe impl Send for Chasm {}

static CHASM: Mutex<Option<Chasm>> = Mutex::new(None);

fn with<R>(none: R, f: impl FnOnce(&mut Chasm) -> R) -> R {
    let run = std::panic::AssertUnwindSafe(|| {
        let mut guard = CHASM.lock().unwrap_or_else(|poisoned| poisoned.into_inner());
        guard.as_mut().map(f)
    });
    match std::panic::catch_unwind(run) {
        Ok(Some(value)) => value,
        Ok(None) => none,
        Err(_) => {
            tracing::error!("blvr_chasm: a call panicked - nothing done");
            none
        }
    }
}

fn now_qpc() -> i64 {
    let mut now = 0i64;
    unsafe {
        let _ = windows::Win32::System::Performance::QueryPerformanceCounter(&mut now);
    }
    now
}

#[unsafe(no_mangle)]
pub extern "C" fn blvr_chasm_abi() -> u32 {
    ABI
}

/// Finds the runtime's shared memory (`RUSTVR_LINK`, or the protocol's own name). 1 when a runtime
/// is there and alive; 0 when none is - then nothing is kept and the game runs as without VR.
/// `log` gets every line this library and the SDK have to say.
///
/// # Safety
/// `name` is a NUL-terminated string; `log`, when given, stays callable until the process ends.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_open(name: *const c_char, log: Option<unsafe extern "C" fn(*const c_char)>) -> i32 {
    log::install(log);
    let name = if name.is_null() { "blacklist".to_owned() } else { unsafe { CStr::from_ptr(name) }.to_string_lossy().into_owned() };
    let mapping = std::env::var("RUSTVR_LINK").unwrap_or_else(|_| DEFAULT_MAPPING.to_owned());
    let link = match Link::open(&mapping) {
        Ok(link) => link,
        Err(error) => {
            tracing::info!("blvr_chasm: no runtime on {mapping} ({error})");
            return 0;
        }
    };
    if !link.runtime_alive() {
        tracing::info!("blvr_chasm: the runtime on {mapping} (pid {}) does not beat - a stale mapping", link.runtime_pid());
        return 0;
    }
    tracing::info!("blvr_chasm: the runtime (pid {}) is on {mapping}", link.runtime_pid());
    let chasm = Chasm {
        name,
        mapping,
        link,
        adapter: None,
        request: TargetRequest::default(),
        state: bytemuck::allocation::zeroed_box(),
        state_frame: 0,
        last_index: 0,
        gun_wanted: GUN_NONE,
        guns: Default::default(),
        table_seq: 0,
        objects: bytemuck::allocation::zeroed_box(),
        hud_wanted: None,
        hud_written: None,
        started: Instant::now(),
    };
    *CHASM.lock().unwrap_or_else(|poisoned| poisoned.into_inner()) = Some(chasm);
    1
}

/// The runtime's newest frame. `wait_ms` > 0 waits that long for one newer than the last given;
/// when none comes the last one is given again. 0 when there is none at all.
///
/// # Safety
/// `out` points to a [`Frame`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_frame(wait_ms: u32, out: *mut Frame) -> i32 {
    if out.is_null() {
        return 0;
    }
    with(0, |chasm| {
        let frame = match chasm.adapter.as_mut() {
            Some(adapter) => {
                let rt = if wait_ms > 0 { adapter.wait_frame(wait_ms) } else { adapter.poll() };
                rt.or_else(|| adapter.last_frame().copied()).map(|rt| frame_of(&rt, adapter.connected()))
            }
            None => bare_frame(chasm, wait_ms).map(|rt| frame_of(&rt, false)),
        };
        keep_gun(chasm);
        keep_hud(chasm);
        match frame {
            Some(frame) => {
                unsafe { out.write(frame) };
                1
            }
            None => 0,
        }
    })
}

/// What the player's hands ask for in the frame [`blvr_chasm_frame`] gave last. 0 before the
/// runtime has acknowledged the adapter: nothing is asked of the game then.
///
/// # Safety
/// `out` points to a [`Hands`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_hands(out: *mut Hands) -> i32 {
    if out.is_null() {
        return 0;
    }
    with(0, |chasm| {
        let hands = chasm.adapter.as_ref().filter(|adapter| adapter.connected()).and_then(|adapter| adapter.last_frame().map(hands_of));
        match hands {
            Some(hands) => {
                unsafe { out.write(hands) };
                1
            }
            None => 0,
        }
    })
}

/// The player's body as the runtime solved it last (its `BODY_VALID` set). 0 while there is none:
/// no adapter, the runtime not acknowledging it, or no body solved yet.
///
/// # Safety
/// `out` points to a [`Body`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_body(out: *mut Body) -> i32 {
    if out.is_null() {
        return 0;
    }
    with(0, |chasm| {
        let body = chasm.adapter.as_ref().and_then(|adapter| adapter.read_body()).map(|rt| body_of(&rt));
        match body {
            Some(body) => {
                unsafe { out.write(body) };
                1
            }
            None => 0,
        }
    })
}

/// Shows the game's interface in pieces (`HUDL_*` flags, the pieces), or as one panel again
/// (`count` 0). Kept, and written to the runtime whenever it changes and after each reconnect.
///
/// # Safety
/// `pieces` points to `count` [`HudPiece`]s (or is null with `count` 0).
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_hud(flags: u32, pieces: *const HudPiece, count: u32) {
    let wanted = if pieces.is_null() || count == 0 {
        (0, Vec::new())
    } else {
        (flags, unsafe { std::slice::from_raw_parts(pieces, count.min(rustvr_protocol::MAX_HUD_ELEMENTS as u32) as usize) }.to_vec())
    };
    with((), |chasm| {
        chasm.hud_wanted = Some(wanted);
        keep_hud(chasm);
    });
}

/// Writes the interface's layout where the plugin asked for another one, or the runtime connected
/// anew. Nothing while what it has is what is wanted.
fn keep_hud(chasm: &mut Chasm) {
    let Some(adapter) = chasm.adapter.as_ref().filter(|adapter| adapter.connected()) else { return };
    let Some((flags, pieces)) = chasm.hud_wanted.clone() else { return };
    let on = adapter.connections();
    if chasm.hud_written.as_ref().is_some_and(|(f, p, c)| *f == flags && *p == pieces && *c == on) {
        return;
    }
    if adapter.write_hud_layout(&hud_layout_of(flags, &pieces)) {
        tracing::info!("blvr_chasm: the interface goes to the runtime in {} piece(s), flags {flags:#x}", pieces.len());
        chasm.hud_written = Some((flags, pieces, on));
    }
}

/// Before there is an adapter: the runtime writes its frames whether a game is connected or not.
/// Gives the runtime the guns that are wanted where it does not have them - asked for anew, the
/// runtime started anew, the game's ammunition known now - and the game's counts as they change.
/// One table holds them all; a gun not registered anew keeps its own `spawn_seq` in it, and stays
/// where it is. Every frame; nothing while the runtime has what is wanted.
fn keep_gun(chasm: &mut Chasm) {
    let Some(adapter) = chasm.adapter.as_ref().filter(|adapter| adapter.connected()) else { return };
    let connections = adapter.connections();
    let wanted = GUNS.map(|kind| if chasm.gun_wanted & kind != 0 { kind } else { GUN_NONE });
    let rounds = [0, 1].map(|i| gun::rounds_of(chasm.guns[i].ammo));
    let writes = [0, 1].map(|i| {
        let write = gun::what_to_write(wanted[i], rounds[i], chasm.guns[i].written, connections);
        gun::with_fire(write, wanted[i], chasm.guns[i].fire_written, chasm.guns[i].fire)
    });
    if writes.iter().all(|write| *write == Write::Nothing) {
        return;
    }
    let generations = [0, 1].map(|i| match writes[i] {
        Write::Register => chasm.guns[i].generation.wrapping_add(1).max(1),
        _ => chasm.guns[i].generation,
    });
    let seq = chasm.table_seq.wrapping_add(1).max(1);
    let fires = [0, 1].map(|i| chasm.guns[i].fire);
    if !adapter.write_objects(&gun::table_of(chasm.gun_wanted, generations, seq, rounds, fires)) {
        return;
    }
    chasm.table_seq = seq;
    for i in 0..2 {
        let slot = &mut chasm.guns[i];
        let pouch_before = slot.written.and_then(|last| last.rounds).map(|last| last.pouch);
        slot.written = Some(Written { gun: wanted[i], on: connections, rounds: rounds[i] });
        slot.fire_written = slot.fire;
        match writes[i] {
            Write::Register => {
                slot.generation = generations[i];
                let place = if GUNS[i] == GUN_PISTOL { "a pistol in the right hip holster" } else { "a long gun over the right shoulder" };
                let what = match (wanted[i], rounds[i]) {
                    (GUN_NONE, _) => format!("no {}", if GUNS[i] == GUN_PISTOL { "pistol" } else { "long gun" }),
                    (_, Some(rounds)) => format!(
                        "{place} with the game's {} round(s), magazines of {} from a pouch that hands {}",
                        rounds.gun, rounds.capacity, rounds.pouch
                    ),
                    (_, None) => format!("{place} and its magazines, its own rounds"),
                };
                tracing::info!("blvr_chasm: the runtime's world has {what} of the game's (registration {})", generations[i]);
            }
            Write::Rewrite => {
                if let Some(rounds) = rounds[i].filter(|rounds| Some(rounds.pouch) != pouch_before) {
                    tracing::info!("blvr_chasm: the pouch hands {} of the game's for gun {} now", rounds.pouch, GUNS[i]);
                }
            }
            Write::Nothing => {}
        }
    }
}

/// The game's ammunition for gun `gun` (`GUN_PISTOL` or `GUN_RIFLE`): the rounds in its magazine,
/// whether the game counts one more in its chamber (not 0), those in reserve, and what a full
/// magazine holds. `capacity` 0: not known now - the last known stands, and with none known the
/// runtime keeps its own count. Each tick; the runtime is told only what changed.
#[unsafe(no_mangle)]
pub extern "C" fn blvr_chasm_gun_ammo(gun: u32, magazine: u32, chambered: u32, reserve: u32, capacity: u32) {
    with((), |chasm| {
        if let (Some(i), true) = (gun::index_of(gun), capacity != 0) {
            chasm.guns[i].ammo = Some(GameAmmo { magazine, chambered: chambered != 0, reserve, capacity });
        }
        keep_gun(chasm);
    })
}

/// How the game's weapon for gun `gun` fires: on while its trigger is held (`automatic` not 0) or
/// a round a pull, `rounds_per_second` (0 or less: not known - the last known stands). A change
/// registers the gun anew. Each tick.
#[unsafe(no_mangle)]
pub extern "C" fn blvr_chasm_gun_fire(gun: u32, automatic: u32, rounds_per_second: f32) {
    with((), |chasm| {
        if let (Some(i), true) = (gun::index_of(gun), rounds_per_second > 0.0 && rounds_per_second.is_finite()) {
            chasm.guns[i].fire = Some(Fire { automatic: automatic != 0, rounds_per_second });
        }
        keep_gun(chasm);
    })
}

/// Which guns the runtime's hands get: `GUN_PISTOL`, `GUN_RIFLE`, both or none. An object of the game's makes
/// the runtime draw its own body and keep the trigger for its own hands, so a gun is asked for
/// only while that body is wanted. Asked for anew it lies in its holster again, holding the
/// game's rounds ([`blvr_chasm_gun_ammo`]) or, with none known, a full magazine of its own.
#[unsafe(no_mangle)]
pub extern "C" fn blvr_chasm_gun(kind: u32) {
    with((), |chasm| {
        chasm.gun_wanted = kind & (GUN_PISTOL | GUN_RIFLE);
        keep_gun(chasm);
    })
}

/// Gun `gun` as the runtime has it now. 0 while it has no such gun of this game's.
///
/// # Safety
/// `out` points to a [`GunState`] to write.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_gun_state(gun: u32, out: *mut GunState) -> i32 {
    let Some(i) = gun::index_of(gun) else { return 0 };
    if out.is_null() {
        return 0;
    }
    with(0, |chasm| {
        let Some(adapter) = chasm.adapter.as_ref() else { return 0 };
        if !matches!(chasm.guns[i].written, Some(Written { gun: written, on, .. }) if written == gun && on == adapter.connections()) {
            chasm.guns[i].memory.forget();
            return 0;
        }
        // A state that cannot be read in this tick - the runtime in the middle of writing it, or
        // its table without the gun for a moment - is the last one's for a while (gun.rs).
        let (read, why) = if !adapter.read_object_states(&mut chasm.objects) {
            (None, "its objects' states could not be read")
        } else {
            (gun::state_of(&chasm.objects, gun, chasm.guns[i].generation), "its objects' states have no such gun")
        };
        let now_ms = chasm.started.elapsed().as_millis() as u64;
        let memory = &mut chasm.guns[i].memory;
        let was_carried = memory.carried();
        let state = memory.read(read, now_ms);
        if read.is_none() && state.is_some() && was_carried == 0 {
            tracing::info!("blvr_chasm: the gun's state stands in from the tick before - {why}");
        } else if read.is_some() && was_carried > 1 {
            tracing::info!("blvr_chasm: the gun's state is read again, after {was_carried} tick(s) on the last one");
        } else if read.is_none() && state.is_none() && was_carried > 0 {
            tracing::info!("blvr_chasm: the gun's state stayed away for more than {} ms - {why}", gun::GUN_CARRY_MS);
        }
        match state {
            Some(state) => {
                unsafe { out.write(state) };
                1
            }
            None => 0,
        }
    })
}

fn bare_frame(chasm: &mut Chasm, wait_ms: u32) -> Option<RtFrame> {
    let deadline = Instant::now() + Duration::from_millis(wait_ms as u64);
    loop {
        let rt = chasm.link.read_rt_frame();
        let left = deadline.saturating_duration_since(Instant::now());
        match rt {
            Some(rt) if rt.frame_index != chasm.last_index || left.is_zero() => {
                chasm.last_index = rt.frame_index;
                return Some(rt);
            }
            None if left.is_zero() => return None,
            _ => {
                chasm.link.wait_frame(left.as_millis().min(20) as u32);
            }
        }
    }
}

/// What to render into: the colour format's family (`DXGI_FORMAT`; 0: R8G8B8A8), the `TGT_*`
/// wanted beside the eyes, and the sizes (0: the runtime's choice). Taken with the next state.
#[unsafe(no_mangle)]
pub extern "C" fn blvr_chasm_request(color_format: u32, flags: u32, eye_w: u32, eye_h: u32, hud_w: u32, hud_h: u32) {
    with((), |chasm| {
        let request = TargetRequest { color_format, flags, eye_w, eye_h, hud_w, hud_h, aux_size: 0, _pad: 0 };
        chasm.request = request;
        if let Some(adapter) = chasm.adapter.as_mut() {
            adapter.cfg.request = request;
        }
    })
}

/// Connects on the game's device (an `ID3D11Device`), on which the runtime's textures are opened.
/// 1 when the adapter stands; the runtime acknowledges it within its next frames.
///
/// # Safety
/// `device` is a live `ID3D11Device` that outlives [`blvr_chasm_close`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_attach(device: *mut c_void) -> i32 {
    with(0, |chasm| {
        let Some(device) = (unsafe { ID3D11Device::from_raw_borrowed(&device) }) else { return 0 };
        let gpu = match Gpu::from_device(device) {
            Ok(gpu) => gpu,
            Err(error) => {
                tracing::warn!("blvr_chasm: the game's device cannot open shared textures: {error:#}");
                return 0;
            }
        };
        let mut cfg = AdapterConfig::new(&chasm.name);
        cfg.mapping = chasm.mapping.clone();
        cfg.request = chasm.request;
        tracing::info!("blvr_chasm: connecting as '{}' on {}", chasm.name, gpu.adapter_name());
        chasm.adapter = Some(Adapter::new(gpu, cfg));
        1
    })
}

/// The back slot's textures, held for this adapter until [`blvr_chasm_submit`]. 0 while the
/// runtime has not acknowledged the adapter or its textures are not open yet.
///
/// # Safety
/// `out` points to a [`Slot`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_begin(out: *mut Slot) -> i32 {
    if out.is_null() {
        return 0;
    }
    with(0, |chasm| {
        let Some(adapter) = chasm.adapter.as_mut() else { return 0 };
        let Some(targets) = adapter.targets().copied() else { return 0 };
        let Some(textures) = adapter.begin_slot() else { return 0 };
        let slot = Slot {
            eyes: [textures.eyes[0].tex.as_raw(), textures.eyes[1].tex.as_raw()],
            hud: textures.hud.as_ref().map_or(std::ptr::null_mut(), |hud| hud.tex.as_raw()),
            eye_w: targets.eye_w,
            eye_h: targets.eye_h,
            hud_w: targets.hud_w,
            hud_h: targets.hud_h,
            format: targets.color_format,
            generation: targets.generation,
        };
        unsafe { out.write(slot) };
        1
    })
}

/// Publishes the slot [`blvr_chasm_begin`] gave. 0 when none was held.
///
/// # Safety
/// `submit` points to a [`Submit`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_submit(submit: *const Submit) -> i32 {
    if submit.is_null() {
        return 0;
    }
    let submit = unsafe { submit.read() };
    with(0, |chasm| {
        chasm.adapter.as_mut().is_some_and(|adapter| {
            let mut info = slot_info_of(&submit);
            // The interface's pieces are cut from the picture handed over with this layout.
            info.hud_layout = adapter.hud_layout_seq();
            adapter.submit(info)
        }) as i32
    })
}

/// Says what the game is doing, and where the plugin has the player.
///
/// # Safety
/// `state` points to a [`State`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn blvr_chasm_state(state: *const State) {
    if state.is_null() {
        return;
    }
    let state = unsafe { state.read() };
    with((), |chasm| {
        chasm.state_frame += 1;
        fill_game_state(&mut chasm.state, &state, &chasm.name, chasm.request, chasm.state_frame, now_qpc());
        chasm.link.write_game_state(&chasm.state);
    })
}

/// Lets go of the runtime: the slot held, the textures, the shared memory.
#[unsafe(no_mangle)]
pub extern "C" fn blvr_chasm_close() {
    *CHASM.lock().unwrap_or_else(|poisoned| poisoned.into_inner()) = None;
}

#[cfg(test)]
mod tests {
    use super::*;
    use rustvr_protocol::{GS_IN_GAME, SLOT_STEREO};

    fn pose(x: f32) -> Pose {
        Pose { pos: [x, 1.6, 0.2], valid: 1, rot: [0.0, 0.0, 0.0, 1.0] }
    }

    #[test]
    fn a_slot_is_described_as_the_plugin_says() {
        let submit = Submit {
            frame_index: 41,
            flags: SLOT_STEREO,
            hud_aspect: 1.5,
            eye_pose: [pose(-0.03), pose(0.03)],
            fov: [Fov { left: -1.1, right: 0.9, up: 1.0, down: -1.2 }; 2],
            eye_map: [SlotMap { origin: [0.1, 1.6, 0.2], body_yaw: 0.5, anchor: [10.0, 2.0, -4.0], world_per_meter: 1.0 }; 2],
        };
        let info = slot_info_of(&submit);
        assert_eq!(info.frame_index, 41);
        assert_eq!(info.flags, SLOT_STEREO);
        assert_eq!(info.eye_pose[1].pos[0], 0.03);
        assert_eq!(info.fov[0].down, -1.2);
        assert_eq!(info.eye_map[1].anchor, [10.0, 2.0, -4.0]);
        assert_eq!(info.hud_aspect, 1.5);
        assert_eq!(info.generation, 0, "the SDK fills it in");
        assert_eq!((info.depth_flags, info.player_frame, info.states_frame), (0, 0, 0), "nothing else is claimed");
    }

    #[test]
    fn a_state_keeps_the_name_the_request_and_the_plugins_mapping() {
        let mut into = GameState::zeroed();
        let mut state = State { flags: GS_IN_GAME, eye_above_feet: 1.6, game_zoom: 0.0, _pad: 0, time_qpc: 0, tracking: TrackingState::default() };
        state.tracking.body_yaw = 0.7;
        state.tracking.anchor = [1.0, 2.0, 3.0];
        let request = TargetRequest { eye_w: 2560, eye_h: 2570, ..TargetRequest::default() };
        fill_game_state(&mut into, &state, "blacklist", request, 9, 1234);
        assert_eq!(&into.name[..10], b"blacklist\0");
        assert_eq!((into.request.eye_w, into.request.eye_h), (2560, 2570));
        assert_eq!((into.flags, into.frame), (GS_IN_GAME, 9));
        assert_eq!(into.time_qpc, 1234, "no time of the game's own: now");
        assert_eq!(into.game_zoom, 1.0, "no zoom said: none");
        assert_eq!(into.tracking.body_yaw, 0.7);
        assert_eq!(into.tracking.anchor, [1.0, 2.0, 3.0]);

        state.time_qpc = 77;
        state.game_zoom = 2.0;
        fill_game_state(&mut into, &state, "blacklist", request, 10, 1234);
        assert_eq!((into.time_qpc, into.game_zoom, into.frame), (77, 2.0, 10));
    }

    #[test]
    fn the_interfaces_pieces_are_the_protocols_elements() {
        let pieces = [
            HudPiece { role: rustvr_protocol::HUD_AMMO, flags: 0, uv: [0.8, 0.85, 0.93, 0.97], scale: 0.0, opacity: 0.0 },
            HudPiece { role: rustvr_protocol::HUD_STATUS, flags: 0, uv: [0.15, 0.85, 0.33, 0.95], scale: 1.5, opacity: 0.8 },
        ];
        let layout = hud_layout_of(rustvr_protocol::HUDL_REST_HIDDEN, &pieces);
        assert_eq!((layout.count, layout.flags), (2, rustvr_protocol::HUDL_REST_HIDDEN));
        assert_eq!(layout.elements[0].role, rustvr_protocol::HUD_AMMO);
        assert_eq!(layout.elements[1].uv, [0.15, 0.85, 0.33, 0.95]);
        assert_eq!((layout.elements[1].scale, layout.elements[1].opacity), (1.5, 0.8));
        assert_eq!(hud_layout_of(0, &[]).count, 0, "no pieces: one panel");
    }

    #[test]
    fn the_body_is_the_runtimes_solved_joints() {
        let mut rt = rustvr_protocol::RtBody::zeroed();
        rt.frame_index = 12;
        rt.flags = rustvr_protocol::BODY_VALID;
        rt.eye_height = 1.72;
        rt.scale = 1.01;
        rt.visibility = rustvr_protocol::BODYVIS_FULL;
        for (i, joint) in rt.joints.iter_mut().enumerate() {
            *joint = pose(i as f32);
        }
        let body = body_of(&rt);
        assert_eq!((body.frame_index, body.flags, body.visibility), (12, rustvr_protocol::BODY_VALID, rustvr_protocol::BODYVIS_FULL));
        assert_eq!((body.eye_height, body.scale), (1.72, 1.01));
        assert_eq!(body.joints.len(), 22, "the protocol's 22 joints");
        assert_eq!(body.joints[13].pos[0], 13.0, "each in its place: the right hand the 14th");
        assert_eq!(body.joints[21].valid, 1);
        let mut rt2 = rt;
        rt2.fingers[1].curl = [0.1, 0.2, 0.3, 0.4, 0.5];
        assert_eq!(body_of(&rt2).fingers[1].curl[4], 0.5, "the right hand's fingers, the little one last");
    }

    #[test]
    fn a_frame_is_the_runtimes_own() {
        let mut rt = RtFrame::zeroed();
        rt.frame_index = 7;
        rt.flags = rustvr_protocol::RT_ACTIVE;
        rt.refresh_hz = 90.0;
        rt.eye_size = [2560, 2570];
        rt.hmd = pose(0.0);
        rt.eyes = [pose(-0.03), pose(0.03)];
        rt.tracking.recenter_seq = 3;
        let frame = frame_of(&rt, true);
        assert_eq!((frame.frame_index, frame.connected, frame.eye_size), (7, 1, [2560, 2570]));
        assert_eq!(frame.eyes[0].pos[0], -0.03);
        assert_eq!(frame.tracking.recenter_seq, 3);
        assert_eq!(frame_of(&rt, false).connected, 0);
    }

    #[test]
    fn the_hands_are_the_frames_intents() {
        let mut rt = RtFrame::zeroed();
        rt.frame_index = 9;
        rt.intents.move_xy = [0.25, -1.0];
        rt.intents.fire = 0.5;
        rt.intents.flags = rustvr_protocol::INT_MENU_MODE | rustvr_protocol::INT_CURSOR;
        rt.intents.held = rustvr_protocol::Action::Fire.bit() | rustvr_protocol::Action::Sprint.bit();
        rt.intents.presses[rustvr_protocol::Action::Reload as usize] = 3;
        rt.intents.cursor_uv = [0.1, 0.9];
        rt.intents.scroll = -2.0;
        rt.intents.aim_dir = [0.0, 0.0, 1.0];
        rt.intents.weapon_to_tracking[15] = 1.0;
        let hands = hands_of(&rt);
        assert_eq!((hands.frame_index, hands.move_xy, hands.fire), (9, [0.25, -1.0], 0.5));
        assert_eq!(hands.flags, (1 << 4) | (1 << 5));
        assert_eq!(hands.held, 1 | (1 << 4));
        assert_eq!((hands.presses[7], hands.presses[0]), (3, 0));
        assert_eq!((hands.cursor_uv, hands.scroll, hands.aim_dir[2], hands.weapon_to_tracking[15]), ([0.1, 0.9], -2.0, 1.0, 1.0));
    }
}
