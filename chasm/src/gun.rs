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
//! takes one). With one, a fresh magazine comes from the chest or the belt, unlimited: the game
//! keeps the real count, and the plugin reloads the game's gun when a magazine is seated.

use bytemuck::Zeroable;
use rustvr_protocol::{
    MAX_OBJECTS, OBJ_MAGAZINE, OBJ_WEAPON, OBJF_GRABBABLE, OBJF_HOLSTERABLE, OBJF_TEMPLATE, ObjectDesc, ObjectStates, ObjectTable, Pose,
    SHAPE_BOX, SLOT_HIP_RIGHT, WPN_PISTOL, set_name,
};

/// Which gun the plugin asks for ([`crate::blvr_chasm_gun`]).
pub const GUN_NONE: u32 = 0;
pub const GUN_PISTOL: u32 = 1;

const GUN_ID: u32 = 1;
const MAGAZINE_ID: u32 = 2;
const AMMO: u32 = 1;
const MAGAZINE_ROUNDS: u32 = 15;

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

/// The pistol. No rack and no slide lock: a magazine seated chambers by itself, the simplest
/// reload the rig has. `grip_rot` left zero: the barrel follows the controller's aim ray.
fn pistol(spawn_seq: u32) -> ObjectDesc {
    let mut gun = ObjectDesc::zeroed();
    gun.id = GUN_ID;
    gun.kind = OBJ_WEAPON;
    gun.flags = OBJF_GRABBABLE | OBJF_HOLSTERABLE;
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
    gun.capacity = MAGAZINE_ROUNDS;
    gun.ammo_type = AMMO;
    gun.weapon_flags = WPN_PISTOL;
    gun.fire_rate = 6.0;
    set_name(&mut gun.name, "blacklist/pistol");
    gun
}

fn magazine(well: [f32; 3]) -> ObjectDesc {
    let mut mag = ObjectDesc::zeroed();
    mag.id = MAGAZINE_ID;
    mag.kind = OBJ_MAGAZINE;
    mag.flags = OBJF_GRABBABLE | OBJF_TEMPLATE;
    mag.shape = SHAPE_BOX;
    mag.half_extents = [0.012, 0.05, 0.016];
    mag.center = [0.0, -0.07, -0.02];
    mag.mass = 0.25;
    mag.mag_well = well;
    mag.capacity = MAGAZINE_ROUNDS;
    mag.rounds = MAGAZINE_ROUNDS;
    mag.ammo_type = AMMO;
    set_name(&mut mag.name, "blacklist/magazine");
    mag
}

/// The table of the game's objects for the runtime: empty for no gun, else the gun and its
/// magazine template. `spawn_seq`: another one puts the gun back into its holster, full.
pub fn table_of(kind: u32, spawn_seq: u32) -> Box<ObjectTable> {
    let mut table: Box<ObjectTable> = bytemuck::allocation::zeroed_box();
    table.seq = spawn_seq;
    if kind == GUN_PISTOL {
        let gun = pistol(spawn_seq);
        table.descs[0] = gun;
        table.descs[1] = magazine(gun.mag_well);
        table.count = 2;
    }
    table
}

/// Whether the table has to be written: the runtime does not have what is wanted. `written`: the
/// gun last written and the connection it was written on ([`rustvr_adapter::Adapter::connections`]
/// - another one is a runtime that knows nothing of the game yet). No gun wanted and none ever
/// written: nothing to write, the runtime has no object of this game's.
pub fn needs_writing(wanted: u32, written: Option<(u32, u32)>, connections: u32) -> bool {
    match written {
        None => wanted != GUN_NONE,
        Some((_, on)) if on != connections => wanted != GUN_NONE,
        Some((gun, _)) => gun != wanted,
    }
}

/// The gun among the runtime's objects, or none while the runtime has not got it yet.
pub fn state_of(states: &ObjectStates, generation: u32) -> Option<GunState> {
    let count = (states.count as usize).min(MAX_OBJECTS);
    let state = states.states[..count].iter().find(|state| state.id == GUN_ID)?;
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
    use rustvr_protocol::{OS_HELD_RIGHT, OS_TRACKING, WPN_NEEDS_RACK, WPN_SLIDE_LOCKS};

    #[test]
    fn no_gun_is_an_empty_table() {
        let table = table_of(GUN_NONE, 3);
        assert_eq!(table.count, 0);
        assert!(table.descs.iter().all(|desc| desc.id == 0));
        assert_eq!(table_of(77, 3).count, 0, "a gun this library does not know: none");
    }

    #[test]
    fn the_pistol_comes_with_its_magazine_in_the_right_hip_holster() {
        let table = table_of(GUN_PISTOL, 7);
        assert_eq!(table.count, 2);
        let (gun, mag) = (&table.descs[0], &table.descs[1]);
        assert_eq!((gun.id, gun.kind), (GUN_ID, OBJ_WEAPON));
        assert_eq!((gun.spawn_seq, gun.start_slot), (7, 1 + SLOT_HIP_RIGHT));
        assert_ne!(gun.flags & OBJF_GRABBABLE, 0);
        assert_eq!(gun.flags & OBJF_TEMPLATE, 0);
        assert_eq!(gun.weapon_flags & (WPN_NEEDS_RACK | WPN_SLIDE_LOCKS), 0, "a magazine seated chambers by itself");
        assert_ne!(gun.weapon_flags & WPN_PISTOL, 0);
        assert!(gun.mass > 0.0 && gun.half_extents.iter().all(|half| *half > 0.0) && gun.fire_rate > 0.0);
        assert_eq!((mag.id, mag.kind), (MAGAZINE_ID, OBJ_MAGAZINE));
        assert_ne!(mag.flags & OBJF_TEMPLATE, 0);
        assert_eq!(mag.ammo_type, gun.ammo_type, "the gun takes this magazine");
        assert_eq!((mag.capacity, mag.rounds), (gun.capacity, gun.capacity));
        assert_eq!(mag.mag_well, gun.mag_well);
        assert_eq!(mag.start_slot, 0, "a template lies nowhere");
        assert_ne!(table_of(GUN_PISTOL, 8).descs[0].spawn_seq, gun.spawn_seq, "registered anew: placed anew");
    }

    #[test]
    fn the_table_is_written_when_the_runtime_lacks_what_is_wanted() {
        assert!(!needs_writing(GUN_NONE, None, 1), "no gun wanted, none ever written: the runtime is left alone");
        assert!(needs_writing(GUN_PISTOL, None, 1), "a gun wanted for the first time");
        assert!(!needs_writing(GUN_PISTOL, Some((GUN_PISTOL, 1)), 1), "the runtime has it");
        assert!(needs_writing(GUN_NONE, Some((GUN_PISTOL, 1)), 1), "the gun is to go");
        assert!(needs_writing(GUN_PISTOL, Some((GUN_NONE, 1)), 1), "and to come back");
        assert!(needs_writing(GUN_PISTOL, Some((GUN_PISTOL, 1)), 2), "a runtime started anew knows nothing of it");
        assert!(!needs_writing(GUN_NONE, Some((GUN_PISTOL, 1)), 2), "and has nothing to take away");
        assert!(!needs_writing(GUN_NONE, Some((GUN_NONE, 1)), 1), "no gun, and the runtime has none");
    }

    #[test]
    fn the_guns_state_is_found_among_the_runtimes_objects() {
        let mut states: Box<ObjectStates> = bytemuck::allocation::zeroed_box();
        assert_eq!(state_of(&states, 1), None, "no objects yet");
        states.count = 2;
        states.states[0].id = MAGAZINE_ID;
        states.states[1].id = GUN_ID;
        states.states[1].flags = OS_TRACKING | OS_HELD_RIGHT;
        states.states[1].shots = 4;
        states.states[1].rounds = 11;
        states.states[1].chambered = 1;
        states.states[1].pose.pos = [0.2, 1.3, 0.4];
        let gun = state_of(&states, 5).expect("the gun is there");
        assert_eq!((gun.flags, gun.shots, gun.rounds, gun.chambered, gun.generation), (OS_TRACKING | OS_HELD_RIGHT, 4, 11, 1, 5));
        assert_eq!(gun.pose.pos, [0.2, 1.3, 0.4]);
        states.count = 1;
        assert_eq!(state_of(&states, 5), None, "beyond the count: not there");
        states.count = 100_000;
        assert!(state_of(&states, 5).is_some(), "a count beyond the table is cut to it");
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
