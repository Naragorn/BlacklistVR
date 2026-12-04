//! The gun the player's hand holds while the runtime's own body stands in the game.
//!
//! With its own body in the world the runtime keeps the trigger for its own hands: a gun is an
//! object the game registers, the hand draws it from a holster, and the runtime counts its shots
//! (the protocol's `world.rs`). The game has no model or rig extracted for the framework yet, so
//! the gun is described by hand - a pistol of ordinary size, its points where the framework's own
//! test pistol has them - and the runtime draws none of it: its hand closes round a gun that is
//! not there until the game draws its own at the pose [`GunState`] gives.
//!
//! A magazine template goes with it. Without one the runtime gives the gun its rounds once and
//! nothing fills it again (read: its `rig/mod.rs` hands a pouch's magazine only to a gun that
//! takes one). With one, a fresh magazine comes from the chest or the belt, and the plugin reloads
//! the game's gun when a magazine is seated.
//!
//! Whose rounds: where the plugin reads the game's ammunition ([`GameAmmo`]) the gun carries the
//! protocol's `OBJF_GAME_AMMO` - it arrives holding what the game's gun holds, and the pouch
//! hands what the game's reload leaves in the magazine ([`pouch_rounds`]), nothing once the
//! game has no round left but the one in the chamber. Without it the runtime keeps its own
//! count: a full magazine, and as many more as the hand takes.

use bytemuck::Zeroable;
use rustvr_protocol::{
    MAX_OBJECTS, OBJ_MAGAZINE, OBJ_WEAPON, OBJF_GAME_AMMO, OBJF_GRABBABLE, OBJF_HOLSTERABLE, OBJF_STAND_IN, OBJF_TEMPLATE, OBJF_TWO_HANDED,
    ObjectDesc, ObjectStates, ObjectTable, Pose, SHAPE_BOX, SLOT_BACK_RIGHT, SLOT_HIP_RIGHT, WPN_AUTOMATIC, WPN_PISTOL, WPN_STOCK, set_name,
};

/// Which guns the plugin asks for ([`crate::blvr_chasm_gun`]), a bit each: the pistol (the game's
/// "primary", its inventory's second slot) and the long gun (its "alternate", the first slot: a
/// rifle, a submachine gun, a shotgun - one description for all of them so far).
pub const GUN_NONE: u32 = 0;
pub const GUN_PISTOL: u32 = 1;
pub const GUN_RIFLE: u32 = 2;
/// The guns in the order of the per-gun lists.
pub const GUNS: [u32; 2] = [GUN_PISTOL, GUN_RIFLE];

const GUN_ID: u32 = 1;
const MAGAZINE_ID: u32 = 2;
const RIFLE_ID: u32 = 3;
const RIFLE_MAGAZINE_ID: u32 = 4;
const AMMO: u32 = 1;
const RIFLE_AMMO: u32 = 2;
const MAGAZINE_ROUNDS: u32 = 15;
const RIFLE_MAGAZINE_ROUNDS: u32 = 30;

/// How the game's weapon fires, as the plugin reads it ([`crate::blvr_chasm_gun_fire`]): on while
/// its trigger is held or a round a pull, and how many rounds a second.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Fire {
    pub automatic: bool,
    pub rounds_per_second: f32,
}

/// Whether two reads are the same fire: the mode, and the rate within a round a minute.
fn same_fire(a: Option<Fire>, b: Option<Fire>) -> bool {
    match (a, b) {
        (Some(a), Some(b)) => a.automatic == b.automatic && (a.rounds_per_second - b.rounds_per_second).abs() * 60.0 < 1.0,
        (a, b) => a.is_none() && b.is_none(),
    }
}

/// [`what_to_write`] with the gun's fire: another fire registers the gun anew, as another magazine
/// size does - the runtime takes a gun's description as it arrives.
pub fn with_fire(write: Write, wanted: u32, written: Option<Fire>, fire: Option<Fire>) -> Write {
    if wanted == GUN_NONE || write == Write::Register || same_fire(written, fire) {
        return write;
    }
    Write::Register
}

/// A gun's place in the per-gun lists; none for anything but one gun.
pub fn index_of(gun: u32) -> Option<usize> {
    GUNS.iter().position(|kind| *kind == gun)
}

/// The gun as the runtime has it, as [`crate::blvr_chasm_gun_state`] gives it.
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct GunState {
    /// `OS_*` of the protocol: in which hand, holstered, whether `pose` is in tracking space.
    pub flags: u32,
    /// Rounds fired so far: each one more is a shot.
    pub shots: u32,
    /// Rounds in the seated magazine.
    pub rounds: u32,
    /// The protocol's count of what is in the chamber.
    pub chambered: u32,
    /// The gun's own origin.
    pub pose: Pose,
    /// One more for every time the gun was registered: its counts start again.
    pub generation: u32,
    pub _pad: u32,
}

const _: () = assert!(size_of::<GunState>() == 56);

/// The game's ammunition for its gun, as the plugin reads it ([`crate::blvr_chasm_gun_ammo`]):
/// the rounds in its magazine, whether the game counts one more in its chamber, those in reserve,
/// and what a full magazine holds.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct GameAmmo {
    pub magazine: u32,
    pub chambered: bool,
    pub reserve: u32,
    pub capacity: u32,
}

/// The game's rounds as the table gives them to the runtime (the protocol's `OBJF_GAME_AMMO`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Rounds {
    /// Every round in the gun as it arrives or is placed anew: the runtime chambers one of them.
    pub gun: u32,
    /// What a magazine from the pouch holds ([`pouch_rounds`]).
    pub pouch: u32,
    /// What a magazine holds when full.
    pub capacity: u32,
}

/// What a magazine from the pouch holds: what the game's own reload would leave in the gun's
/// magazine. That reload tops the magazine up from the reserve and keeps the round in the chamber
/// - MEASURED 2026-12-03 (run chasm-linux-game-ammo of 17:28): 7 in the magazine, one in the
/// chamber and 23 in reserve became 12, one and 18 - so a magazine seated beside the runtime's
/// chambered round makes the game's count. Into an empty gun the runtime chambers one of the
/// magazine's, and the game's reload of an empty gun counts none in the chamber (MEASURED, run
/// chasm-linux-hand-reload of 18:29: 12 and none): the same count again.
///
/// The game's magazine counts even with nothing in reserve. The game reloads an emptied gun by
/// itself (MEASURED, the same runs: with 4 left in reserve it made 4 in the magazine and none in
/// reserve, run of 19:56), and a magazine the hand throws out keeps its rounds in the game: they
/// reach the runtime's gun only through the pouch. Empty only when the game has no round left but
/// the one in the chamber.
pub fn pouch_rounds(ammo: GameAmmo) -> u32 {
    ammo.capacity.min(ammo.magazine.saturating_add(ammo.reserve))
}

/// The table's rounds for the game's ammunition. None where it is not known (no magazine size):
/// the runtime keeps its own, as it does without the game's.
pub fn rounds_of(ammo: Option<GameAmmo>) -> Option<Rounds> {
    let ammo = ammo.filter(|ammo| ammo.capacity != 0)?;
    let gun = ammo.magazine.saturating_add(u32::from(ammo.chambered));
    Some(Rounds { gun, pouch: pouch_rounds(ammo), capacity: ammo.capacity })
}

/// The pistol. No rack and no slide lock: a magazine seated chambers by itself, the simplest
/// reload the rig has. `grip_rot` left zero: the barrel follows the controller's aim ray.
fn pistol(spawn_seq: u32, rounds: Option<Rounds>) -> ObjectDesc {
    let mut gun = ObjectDesc::zeroed();
    gun.id = GUN_ID;
    gun.kind = OBJ_WEAPON;
    gun.flags = OBJF_GRABBABLE | OBJF_HOLSTERABLE;
    if let Some(rounds) = rounds {
        gun.flags |= OBJF_GAME_AMMO;
        gun.rounds = rounds.gun;
    }
    gun.spawn_seq = spawn_seq;
    gun.start_slot = 1 + SLOT_HIP_RIGHT;
    gun.shape = SHAPE_BOX;
    gun.half_extents = [0.015, 0.07, 0.095];
    gun.center = [0.0, -0.01, 0.05];
    gun.mass = 0.9;
    gun.grip = [0.0, -0.04, -0.0275];
    gun.sight = [0.0, 0.053, -0.038];
    gun.muzzle = [0.0, 0.03, 0.14];
    gun.mag_well = [0.0, -0.02, -0.02];
    gun.capacity = rounds.map_or(MAGAZINE_ROUNDS, |rounds| rounds.capacity);
    gun.ammo_type = AMMO;
    gun.weapon_flags = WPN_PISTOL;
    gun.fire_rate = 6.0;
    set_name(&mut gun.name, "blacklist/pistol");
    gun
}

/// The long gun, held with both hands, hanging over the right shoulder. Its points are the
/// framework's own test rifle's (its `rig/tests.rs`, `rifle`), a gun of ordinary size, with no
/// handle to rack. It fires as the game's weapon does where that is known (`fire`): on while the
/// trigger is held, at the game's rate; else a round a pull. `grip_rot` left zero: the barrel
/// follows the controller's aim ray.
fn rifle(spawn_seq: u32, rounds: Option<Rounds>, fire: Option<Fire>) -> ObjectDesc {
    let mut gun = ObjectDesc::zeroed();
    gun.id = RIFLE_ID;
    gun.kind = OBJ_WEAPON;
    gun.flags = OBJF_GRABBABLE | OBJF_HOLSTERABLE | OBJF_TWO_HANDED;
    if let Some(rounds) = rounds {
        gun.flags |= OBJF_GAME_AMMO;
        gun.rounds = rounds.gun;
    }
    gun.spawn_seq = spawn_seq;
    gun.start_slot = 1 + SLOT_BACK_RIGHT;
    gun.shape = SHAPE_BOX;
    gun.half_extents = [0.03, 0.07, 0.42];
    gun.center = [0.0, 0.0, 0.25];
    gun.mass = 3.5;
    gun.grip = [0.0, -0.05, 0.0];
    gun.foregrip = [0.0, -0.03, 0.4];
    gun.sight = [0.0, 0.08, 0.0];
    gun.muzzle = [0.0, 0.03, 0.66];
    gun.mag_well = [0.0, -0.06, 0.15];
    gun.capacity = rounds.map_or(RIFLE_MAGAZINE_ROUNDS, |rounds| rounds.capacity);
    gun.ammo_type = RIFLE_AMMO;
    gun.weapon_flags = WPN_STOCK;
    gun.fire_rate = 10.0;
    if let Some(fire) = fire {
        gun.fire_rate = fire.rounds_per_second;
        if fire.automatic {
            gun.weapon_flags |= WPN_AUTOMATIC;
        }
    }
    gun.recoil_pitch = 3.0;
    gun.recoil_back = 0.01;
    set_name(&mut gun.name, "blacklist/rifle");
    gun
}

fn rifle_magazine(well: [f32; 3], rounds: Option<Rounds>) -> ObjectDesc {
    let mut mag = magazine(well, rounds);
    mag.id = RIFLE_MAGAZINE_ID;
    mag.half_extents = [0.015, 0.06, 0.03];
    mag.center = [0.0, well[1] - 0.06, well[2]];
    mag.mass = 0.4;
    mag.capacity = rounds.map_or(RIFLE_MAGAZINE_ROUNDS, |rounds| rounds.capacity);
    mag.rounds = rounds.map_or(RIFLE_MAGAZINE_ROUNDS, |rounds| rounds.pouch);
    mag.ammo_type = RIFLE_AMMO;
    set_name(&mut mag.name, "blacklist/rifle-magazine");
    mag
}

fn magazine(well: [f32; 3], rounds: Option<Rounds>) -> ObjectDesc {
    let mut mag = ObjectDesc::zeroed();
    mag.id = MAGAZINE_ID;
    mag.kind = OBJ_MAGAZINE;
    mag.flags = OBJF_GRABBABLE | OBJF_TEMPLATE | OBJF_STAND_IN;
    mag.shape = SHAPE_BOX;
    mag.half_extents = [0.012, 0.05, 0.016];
    mag.center = [0.0, -0.07, -0.02];
    mag.mass = 0.25;
    mag.mag_well = well;
    mag.capacity = rounds.map_or(MAGAZINE_ROUNDS, |rounds| rounds.capacity);
    mag.rounds = rounds.map_or(MAGAZINE_ROUNDS, |rounds| rounds.pouch);
    mag.ammo_type = AMMO;
    set_name(&mut mag.name, "blacklist/magazine");
    mag
}

/// The table of the game's objects for the runtime: each gun asked for (`wanted`, [`GUNS`]' bits)
/// and its magazine template. Per gun, in [`GUNS`]' order: `spawn_seqs` - another one puts that
/// gun back into its holster, with the rounds the table gives, and leaves the other where it is;
/// `rounds` - the game's ammunition (none: the runtime's own, a full magazine and as many more as
/// the hand takes). `seq`: another one for every table written, or the runtime does not read it.
pub fn table_of(wanted: u32, spawn_seqs: [u32; 2], seq: u32, rounds: [Option<Rounds>; 2], fires: [Option<Fire>; 2]) -> Box<ObjectTable> {
    let mut table: Box<ObjectTable> = bytemuck::allocation::zeroed_box();
    table.seq = seq;
    let mut count = 0;
    for (i, kind) in GUNS.iter().enumerate() {
        if wanted & kind == 0 {
            continue;
        }
        let (gun, mag) = match *kind {
            GUN_PISTOL => {
                let gun = pistol(spawn_seqs[i], rounds[i]);
                (gun, magazine(gun.mag_well, rounds[i]))
            }
            _ => {
                let gun = rifle(spawn_seqs[i], rounds[i], fires[i]);
                (gun, rifle_magazine(gun.mag_well, rounds[i]))
            }
        };
        table.descs[count] = gun;
        table.descs[count + 1] = mag;
        count += 2;
    }
    table.count = count as u32;
    table
}

/// What the runtime is to be given.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Write {
    /// It has what is wanted.
    Nothing,
    /// The gun anew, or none: placed in its holster with the rounds the table gives.
    Register,
    /// The same gun with the game's counts as they are now: where it is and what it holds stay.
    Rewrite,
}

/// What the runtime was last given, and on which connection
/// ([`rustvr_adapter::Adapter::connections`]).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Written {
    pub gun: u32,
    pub on: u32,
    pub rounds: Option<Rounds>,
}



/// Whether and how the table has to be written. Another connection is a runtime that knows nothing
/// of the game yet. The gun is registered when it is asked for, anew for a new runtime, and when
/// the game's ammunition comes or goes or its magazine size changes - the runtime takes a gun's
/// rounds only as it arrives (its `rig/mod.rs`, `load_game_magazine`). The table is rewritten when
/// only the game's counts changed. No gun wanted and none ever written: nothing, the runtime has
/// no object of this game's.
pub fn what_to_write(wanted: u32, rounds: Option<Rounds>, written: Option<Written>, connections: u32) -> Write {
    let Some(last) = written.filter(|last| last.on == connections) else {
        return if wanted != GUN_NONE { Write::Register } else { Write::Nothing };
    };
    if last.gun != wanted {
        return Write::Register;
    }
    if wanted == GUN_NONE || last.rounds == rounds {
        return Write::Nothing;
    }
    if last.rounds.map(|last| last.capacity) != rounds.map(|now| now.capacity) {
        return Write::Register;
    }
    Write::Rewrite
}

/// Gun `gun` among the runtime's objects, or none while the runtime has not got it yet.
pub fn state_of(states: &ObjectStates, gun: u32, generation: u32) -> Option<GunState> {
    let id = match gun {
        GUN_PISTOL => GUN_ID,
        GUN_RIFLE => RIFLE_ID,
        _ => return None,
    };
    let count = (states.count as usize).min(MAX_OBJECTS);
    let state = states.states[..count].iter().find(|state| state.id == id)?;
    Some(GunState {
        flags: state.flags,
        shots: state.shots,
        rounds: state.rounds,
        chambered: state.chambered,
        pose: state.pose,
        generation,
        _pad: 0,
    })
}

/// For how long the gun's last state stands in for one that could not be read, milliseconds.
pub const GUN_CARRY_MS: u64 = 250;

/// The gun's state over a read that fails.
///
/// The runtime writes its objects' states under a sequence lock, and a reader gives up after a
/// few dozen tries (the protocol's `seq_read_into`): a runtime that is kept from its work in the
/// middle of a write - a capture, a busy machine - leaves a tick of the game without the gun's
/// state. MEASURED 2026-12-03 under Proton (run chasm-linux-first-person): the game's pistol was
/// taken out of the eyes' pictures for one tick four times in 95 s, and the log said "the runtime
/// has no gun" twice, 8 and 10 ms long. The last state stands in for [`GUN_CARRY_MS`]; a gun that
/// is really gone is gone after that.
#[derive(Default)]
pub struct GunMemory {
    last: Option<(GunState, u64)>,
    carried: u32,
}

impl GunMemory {
    /// What a tick is told: the state just read, or the last one read while it is young enough.
    /// `now_ms` on any steady clock.
    pub fn read(&mut self, read: Option<GunState>, now_ms: u64) -> Option<GunState> {
        match read {
            Some(state) => {
                self.last = Some((state, now_ms));
                self.carried = 0;
                Some(state)
            }
            None => match self.last {
                Some((state, at)) if now_ms.saturating_sub(at) <= GUN_CARRY_MS => {
                    self.carried += 1;
                    Some(state)
                }
                _ => {
                    self.last = None;
                    self.carried = 0;
                    None
                }
            },
        }
    }

    /// How many reads in a row the last state has stood in for.
    pub fn carried(&self) -> u32 {
        self.carried
    }

    /// Another gun or another connection: what was read before says nothing about it.
    pub fn forget(&mut self) {
        self.last = None;
        self.carried = 0;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use rustvr_protocol::{OBJF_TWO_HANDED, OS_HELD_RIGHT, OS_TRACKING, SLOT_BACK_RIGHT, WPN_AUTOMATIC, WPN_NEEDS_RACK, WPN_SLIDE_LOCKS};

    #[test]
    fn no_gun_is_an_empty_table() {
        let table = table_of(GUN_NONE, [3, 3], 4, [None, None], [None, None]);
        assert_eq!(table.count, 0);
        assert_eq!(table.seq, 4, "written all the same: the runtime takes it");
        assert!(table.descs.iter().all(|desc| desc.id == 0));
        assert_eq!(table_of(4, [3, 3], 4, [None, None], [None, None]).count, 0, "a gun this library does not know: none");
    }

    #[test]
    fn the_pistol_comes_with_its_magazine_in_the_right_hip_holster() {
        let table = table_of(GUN_PISTOL, [7, 0], 9, [None, None], [None, None]);
        assert_eq!((table.count, table.seq), (2, 9));
        let (gun, mag) = (&table.descs[0], &table.descs[1]);
        assert_eq!((gun.id, gun.kind), (GUN_ID, OBJ_WEAPON));
        assert_eq!((gun.spawn_seq, gun.start_slot), (7, 1 + SLOT_HIP_RIGHT));
        assert_ne!(gun.flags & OBJF_GRABBABLE, 0);
        assert_eq!(gun.flags & (OBJF_TEMPLATE | OBJF_GAME_AMMO), 0, "the game's ammunition not known: the runtime's own");
        assert_eq!(gun.weapon_flags & (WPN_NEEDS_RACK | WPN_SLIDE_LOCKS), 0, "a magazine seated chambers by itself");
        assert_ne!(gun.weapon_flags & WPN_PISTOL, 0);
        assert!(gun.mass > 0.0 && gun.half_extents.iter().all(|half| *half > 0.0) && gun.fire_rate > 0.0);
        assert_eq!((mag.id, mag.kind), (MAGAZINE_ID, OBJ_MAGAZINE));
        assert_ne!(mag.flags & OBJF_TEMPLATE, 0);
        // No model of it anywhere (the game draws its own pistol at the gun, not a magazine): the
        // runtime draws its box, or a magazine out of the gun is unseen (the player, 2026-12-03).
        assert_ne!(mag.flags & OBJF_STAND_IN, 0);
        assert_eq!(mag.ammo_type, gun.ammo_type, "the gun takes this magazine");
        assert_eq!((mag.capacity, mag.rounds), (gun.capacity, gun.capacity));
        assert_eq!(mag.mag_well, gun.mag_well);
        assert_eq!(mag.start_slot, 0, "a template lies nowhere");
        assert_ne!(table_of(GUN_PISTOL, [8, 0], 10, [None, None], [None, None]).descs[0].spawn_seq, gun.spawn_seq, "registered anew: placed anew");
    }

    #[test]
    fn the_long_gun_hangs_over_the_right_shoulder_with_magazines_of_its_own() {
        let table = table_of(GUN_RIFLE, [0, 5], 9, [None, None], [None, None]);
        assert_eq!(table.count, 2, "the long gun and its magazine, no pistol");
        let (gun, mag) = (&table.descs[0], &table.descs[1]);
        assert_eq!((gun.id, gun.kind, gun.spawn_seq), (RIFLE_ID, OBJ_WEAPON, 5));
        assert_eq!(gun.start_slot, 1 + SLOT_BACK_RIGHT);
        assert_ne!(gun.flags & OBJF_TWO_HANDED, 0, "held with both hands");
        assert!(gun.foregrip[2] > gun.grip[2] + 0.2, "the other hand's place well ahead of the grip");
        assert_eq!(gun.weapon_flags & (WPN_PISTOL | WPN_NEEDS_RACK | WPN_AUTOMATIC), 0, "a shot a pull, no rack (the first step)");
        assert_eq!((mag.id, mag.kind), (RIFLE_MAGAZINE_ID, OBJ_MAGAZINE));
        assert_ne!(mag.flags & (OBJF_TEMPLATE | OBJF_STAND_IN), 0);
        assert_eq!(mag.ammo_type, gun.ammo_type);
        assert_eq!(mag.mag_well, gun.mag_well);
        assert_eq!((gun.capacity, mag.capacity), (RIFLE_MAGAZINE_ROUNDS, RIFLE_MAGAZINE_ROUNDS));
    }

    #[test]
    fn both_guns_each_with_its_own_magazines_and_its_own_registration() {
        let pistol_rounds = rounds_of(Some(AMMO_12));
        let rifle_rounds = Some(Rounds { gun: 31, pouch: 30, capacity: 30 });
        let table = table_of(GUN_PISTOL | GUN_RIFLE, [7, 3], 9, [pistol_rounds, rifle_rounds], [None, None]);
        assert_eq!(table.count, 4);
        let ids: Vec<u32> = table.descs[..4].iter().map(|desc| desc.id).collect();
        assert_eq!(ids, [GUN_ID, MAGAZINE_ID, RIFLE_ID, RIFLE_MAGAZINE_ID]);
        assert_eq!((table.descs[0].spawn_seq, table.descs[2].spawn_seq), (7, 3), "each its own: one placed anew leaves the other where it is");
        assert_ne!(table.descs[0].ammo_type, table.descs[2].ammo_type, "the pouch hands each gun its own magazine");
        assert_eq!((table.descs[0].rounds, table.descs[2].rounds), (13, 31));
        assert_eq!((table.descs[1].rounds, table.descs[3].rounds), (12, 30));
    }

    #[test]
    fn the_games_fire_mode_makes_the_long_gun_fire_on_while_held() {
        let fire = Some(Fire { automatic: true, rounds_per_second: 13.3 });
        let table = table_of(GUN_RIFLE, [0, 5], 9, [None, None], [None, fire]);
        assert_ne!(table.descs[0].weapon_flags & WPN_AUTOMATIC, 0);
        assert_eq!(table.descs[0].fire_rate, 13.3, "at the game's rate");
        let single = Some(Fire { automatic: false, rounds_per_second: 4.0 });
        let table = table_of(GUN_RIFLE, [0, 5], 9, [None, None], [None, single]);
        assert_eq!(table.descs[0].weapon_flags & WPN_AUTOMATIC, 0, "a round a pull");
        assert_eq!(table.descs[0].fire_rate, 4.0);
        let table = table_of(GUN_RIFLE, [0, 5], 9, [None, None], [None, None]);
        assert_eq!((table.descs[0].weapon_flags & WPN_AUTOMATIC, table.descs[0].fire_rate), (0, 10.0), "not known: a round a pull, 10 a second");
    }

    #[test]
    fn another_fire_mode_registers_the_gun_anew() {
        let auto = Some(Fire { automatic: true, rounds_per_second: 13.3 });
        let single = Some(Fire { automatic: false, rounds_per_second: 13.3 });
        assert_eq!(with_fire(Write::Nothing, GUN_RIFLE, None, auto), Write::Register, "known now: the runtime takes it only as the gun arrives");
        assert_eq!(with_fire(Write::Nothing, GUN_RIFLE, auto, auto), Write::Nothing, "the same: nothing");
        assert_eq!(with_fire(Write::Rewrite, GUN_RIFLE, auto, single), Write::Register, "another mode");
        assert_eq!(with_fire(Write::Rewrite, GUN_RIFLE, auto, auto), Write::Rewrite, "counts only: rewritten");
        assert_eq!(with_fire(Write::Nothing, GUN_NONE, auto, single), Write::Nothing, "no gun wanted: nothing to change");
        assert_eq!(with_fire(Write::Register, GUN_RIFLE, auto, auto), Write::Register);
        let nearly = Some(Fire { automatic: true, rounds_per_second: 13.31 });
        assert_eq!(with_fire(Write::Nothing, GUN_RIFLE, auto, nearly), Write::Nothing, "a rate within a round a minute: the same");
    }

    #[test]
    fn a_guns_number_and_its_place_in_the_lists() {
        assert_eq!((index_of(GUN_PISTOL), index_of(GUN_RIFLE), index_of(GUN_NONE), index_of(3)), (Some(0), Some(1), None, None));
        assert_eq!(GUNS, [GUN_PISTOL, GUN_RIFLE]);
    }

    /// MEASURED (run chasm-linux-game-ammo, 17:28): the pistol at the mission's start - 12 in the
    /// magazine, one in the chamber, 23 in reserve.
    const AMMO_12: GameAmmo = GameAmmo { magazine: 12, chambered: true, reserve: 23, capacity: 12 };

    fn ammo(magazine: u32, chambered: bool, reserve: u32) -> GameAmmo {
        GameAmmo { magazine, chambered, reserve, capacity: 12 }
    }

    #[test]
    fn with_the_games_ammunition_the_pistol_holds_what_the_games_gun_does() {
        let rounds = rounds_of(Some(AMMO_12)).expect("known");
        let table = table_of(GUN_PISTOL, [7, 0], 9, [Some(rounds), None], [None, None]);
        let (gun, mag) = (&table.descs[0], &table.descs[1]);
        assert_ne!(gun.flags & OBJF_GAME_AMMO, 0);
        assert_eq!((gun.rounds, gun.capacity), (13, 12), "every round of the game's gun, the chambered one among them");
        assert_eq!((mag.rounds, mag.capacity), (12, 12), "the pouch: a full magazine, as the game's reload would leave it");
        assert_eq!(mag.flags & OBJF_GAME_AMMO, 0, "the flag is the gun's");
    }

    #[test]
    fn a_magazine_from_the_pouch_holds_what_the_games_reload_leaves_in_the_magazine() {
        // MEASURED (run chasm-linux-game-ammo, 17:28): 7 in the magazine and one in the chamber,
        // 23 in reserve; the game's reload made them 12, one and 18. A magazine from the pouch
        // goes in beside the chambered round: it has to hold 12, and after the reload still does.
        assert_eq!(pouch_rounds(ammo(7, true, 23)), 12);
        assert_eq!(pouch_rounds(ammo(12, true, 18)), 12);
    }

    #[test]
    fn the_pouch_holds_what_the_games_reload_would_load() {
        assert_eq!(pouch_rounds(ammo(0, false, 23)), 12, "an empty gun: the runtime chambers one of the 12, the game counts none more");
        assert_eq!(pouch_rounds(ammo(2, true, 3)), 5, "all there is: 2 + 3 beside the chambered round");
        assert_eq!(pouch_rounds(ammo(0, true, 1)), 1, "the magazine empty, a round in the chamber: the last one goes in");
        assert_eq!(pouch_rounds(ammo(0, false, 5)), 5);
        assert_eq!(pouch_rounds(ammo(u32::MAX, false, 9)), 12, "no sum runs over");
    }

    #[test]
    fn the_games_magazine_comes_from_the_pouch_when_its_reserve_is_gone() {
        // The game reloads an emptied gun by itself (MEASURED, runs chasm-linux-hand-reload: at
        // 18:29 the 13th shot left 0 and 18 in reserve, 1.7 s later, with no key, 12 and 6; at
        // 19:56 the same with 4 in reserve made 4 and 0). The runtime's gun stays empty: the
        // game's rounds reach it only through the pouch. At 19:56 the pouch handed nothing and
        // the game kept its 4 out of reach.
        assert_eq!(pouch_rounds(ammo(12, false, 6)), 12, "the reload by itself of 18:29");
        assert_eq!(pouch_rounds(ammo(4, false, 0)), 4, "the reload by itself of 19:56, the reserve's last 4");
        assert_eq!(pouch_rounds(ammo(4, true, 0)), 4, "a magazine of 4 thrown out with nothing in reserve: the game still has them");
        assert_eq!(pouch_rounds(ammo(0, true, 0)), 0, "the last round in the chamber: none for a magazine");
        assert_eq!(pouch_rounds(ammo(0, false, 0)), 0, "nothing left anywhere: the pouch is empty");
    }

    #[test]
    fn ammunition_without_a_magazine_size_is_not_known() {
        assert_eq!(rounds_of(None), None);
        assert_eq!(rounds_of(Some(GameAmmo { capacity: 0, ..AMMO_12 })), None);
        assert_eq!(rounds_of(Some(AMMO_12)), Some(Rounds { gun: 13, pouch: 12, capacity: 12 }));
        assert_eq!(rounds_of(Some(ammo(12, false, 23))), Some(Rounds { gun: 12, pouch: 12, capacity: 12 }), "none in the chamber");
        assert_eq!(rounds_of(Some(ammo(u32::MAX, true, 0))).map(|rounds| rounds.gun), Some(u32::MAX), "no sum runs over");
    }

    const ROUNDS: Rounds = Rounds { gun: 13, pouch: 12, capacity: 12 };

    fn written(gun: u32, on: u32, rounds: Option<Rounds>) -> Option<Written> {
        Some(Written { gun, on, rounds })
    }

    #[test]
    fn the_table_is_written_when_the_runtime_lacks_what_is_wanted() {
        assert_eq!(what_to_write(GUN_NONE, None, None, 1), Write::Nothing, "no gun wanted, none ever written: the runtime is left alone");
        assert_eq!(what_to_write(GUN_PISTOL, None, None, 1), Write::Register, "a gun wanted for the first time");
        assert_eq!(what_to_write(GUN_PISTOL, None, written(GUN_PISTOL, 1, None), 1), Write::Nothing, "the runtime has it");
        assert_eq!(what_to_write(GUN_NONE, None, written(GUN_PISTOL, 1, None), 1), Write::Register, "the gun is to go");
        assert_eq!(what_to_write(GUN_PISTOL, None, written(GUN_NONE, 1, None), 1), Write::Register, "and to come back");
        assert_eq!(what_to_write(GUN_PISTOL, None, written(GUN_PISTOL, 1, None), 2), Write::Register, "a runtime started anew knows nothing of it");
        assert_eq!(what_to_write(GUN_NONE, None, written(GUN_PISTOL, 1, None), 2), Write::Nothing, "and has nothing to take away");
        assert_eq!(what_to_write(GUN_NONE, None, written(GUN_NONE, 1, None), 1), Write::Nothing, "no gun, and the runtime has none");
    }

    #[test]
    fn the_games_counts_rewrite_the_table_and_its_magazine_size_registers_the_gun_anew() {
        let fired = Rounds { gun: 12, ..ROUNDS };
        let fewer = Rounds { pouch: 4, ..ROUNDS };
        let bigger = Rounds { capacity: 20, ..ROUNDS };
        let had = written(GUN_PISTOL, 1, Some(ROUNDS));
        assert_eq!(what_to_write(GUN_PISTOL, Some(ROUNDS), had, 1), Write::Nothing, "the same counts");
        assert_eq!(what_to_write(GUN_PISTOL, Some(fired), had, 1), Write::Rewrite, "a shot: the gun stays where it is");
        assert_eq!(what_to_write(GUN_PISTOL, Some(fewer), had, 1), Write::Rewrite, "the reserve went down");
        assert_eq!(what_to_write(GUN_PISTOL, Some(bigger), had, 1), Write::Register, "another magazine size: the gun anew");
        assert_eq!(
            what_to_write(GUN_PISTOL, Some(ROUNDS), written(GUN_PISTOL, 1, None), 1),
            Write::Register,
            "the game's ammunition known now: the runtime takes a gun's rounds only as it arrives"
        );
        assert_eq!(what_to_write(GUN_PISTOL, None, had, 1), Write::Register, "and back to the runtime's own");
        assert_eq!(what_to_write(GUN_PISTOL, Some(fired), had, 2), Write::Register, "a runtime started anew");
        assert_eq!(what_to_write(GUN_NONE, Some(fired), written(GUN_NONE, 1, None), 1), Write::Nothing, "no gun: no counts to give");
    }

    #[test]
    fn the_guns_state_is_found_among_the_runtimes_objects() {
        let mut states: Box<ObjectStates> = bytemuck::allocation::zeroed_box();
        assert_eq!(state_of(&states, GUN_PISTOL, 1), None, "no objects yet");
        states.count = 2;
        states.states[0].id = MAGAZINE_ID;
        states.states[1].id = GUN_ID;
        states.states[1].flags = OS_TRACKING | OS_HELD_RIGHT;
        states.states[1].shots = 4;
        states.states[1].rounds = 11;
        states.states[1].chambered = 1;
        states.states[1].pose.pos = [0.2, 1.3, 0.4];
        let gun = state_of(&states, GUN_PISTOL, 5).expect("the gun is there");
        assert_eq!(state_of(&states, GUN_RIFLE, 5), None, "the other gun is not");
        assert_eq!((gun.flags, gun.shots, gun.rounds, gun.chambered, gun.generation), (OS_TRACKING | OS_HELD_RIGHT, 4, 11, 1, 5));
        assert_eq!(gun.pose.pos, [0.2, 1.3, 0.4]);
        states.count = 1;
        assert_eq!(state_of(&states, GUN_PISTOL, 5), None, "beyond the count: not there");
        states.count = 100_000;
        assert!(state_of(&states, GUN_PISTOL, 5).is_some(), "a count beyond the table is cut to it");
    }

    fn a_state(shots: u32) -> GunState {
        GunState { flags: OS_HELD_RIGHT | OS_TRACKING, shots, rounds: 15, chambered: 1, pose: Pose::zeroed(), generation: 1, _pad: 0 }
    }

    #[test]
    fn a_state_read_is_given_and_kept() {
        let mut memory = GunMemory::default();
        assert_eq!(memory.read(Some(a_state(3)), 1000), Some(a_state(3)));
        assert_eq!(memory.read(Some(a_state(4)), 1010), Some(a_state(4)), "the newest one each time");
    }

    #[test]
    fn a_read_that_fails_gives_the_last_state_for_a_while() {
        let mut memory = GunMemory::default();
        memory.read(Some(a_state(3)), 1000);
        assert_eq!(memory.read(None, 1008), Some(a_state(3)), "the tick after");
        assert_eq!(memory.read(None, 1000 + GUN_CARRY_MS), Some(a_state(3)), "to the end of the while");
        assert_eq!(memory.read(None, 1001 + GUN_CARRY_MS), None, "past it: the runtime has no gun");
        assert_eq!(memory.read(None, 1002 + GUN_CARRY_MS), None);
        assert_eq!(memory.read(Some(a_state(5)), 2000), Some(a_state(5)), "and there again when it is read again");
    }

    #[test]
    fn the_while_counts_from_the_last_state_read_not_from_the_first_failure() {
        let mut memory = GunMemory::default();
        memory.read(Some(a_state(3)), 1000);
        memory.read(None, 1200);
        memory.read(Some(a_state(3)), 1240);
        assert_eq!(memory.read(None, 1240 + GUN_CARRY_MS), Some(a_state(3)));
    }

    #[test]
    fn nothing_read_yet_or_forgotten_gives_nothing() {
        let mut memory = GunMemory::default();
        assert_eq!(memory.read(None, 1000), None, "never read");
        memory.read(Some(a_state(3)), 1000);
        memory.forget();
        assert_eq!(memory.read(None, 1001), None, "forgotten: another gun, another connection");
    }

    #[test]
    fn a_clock_that_went_back_does_not_keep_a_state_for_ever() {
        let mut memory = GunMemory::default();
        memory.read(Some(a_state(3)), 5000);
        assert_eq!(memory.read(None, 4000), Some(a_state(3)), "counted as no time gone");
    }

    #[test]
    fn carried_says_how_often_in_a_row() {
        let mut memory = GunMemory::default();
        memory.read(Some(a_state(3)), 1000);
        assert_eq!(memory.carried(), 0);
        memory.read(None, 1008);
        memory.read(None, 1016);
        assert_eq!(memory.carried(), 2);
        memory.read(Some(a_state(3)), 1024);
        assert_eq!(memory.carried(), 0);
    }
}
