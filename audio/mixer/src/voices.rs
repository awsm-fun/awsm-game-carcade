//! The voices: all of them are there from the start to the end, silent until they are
//! needed, so that nothing is built or thrown away while you play.

use awsm_audio_worklet::{ParamDesc, Processor};

/// One family of sounds: a crate in sounds/, and how many of it can sound at once.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
#[repr(usize)]
pub enum Family {
    Engine,
    Road,
    Impact,
    Weapon,
    Flight,
    Place,
    Interface,
    Music,
    Wheel,
    Tram,
    Water,
    Claw,
    Runaway,
    Crane,
    Storm,
}

/// What a volume in the settings belongs to.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
#[repr(usize)]
pub enum Bus {
    Effects,
    Engines,
    Music,
}
pub const BUSES: usize = 3;

pub struct FamilySpec {
    pub family: Family,
    pub name: &'static str,
    pub params: &'static [ParamDesc],
    pub voices: usize,
    pub bus: Bus,
    /// It has a place in the world. The others are all around you.
    pub placed: bool,
}

const fn spec<P: Processor>(
    family: Family,
    name: &'static str,
    voices: usize,
    bus: Bus,
    placed: bool,
) -> FamilySpec {
    FamilySpec {
        family,
        name,
        params: P::PARAMS,
        voices,
        bus,
        placed,
    }
}

pub const FAMILIES: [FamilySpec; 15] = [
    // One for each car.
    spec::<engine::Engine>(Family::Engine, "engine", 4, Bus::Engines, true),
    spec::<road::Road>(Family::Road, "road", 4, Bus::Effects, true),
    spec::<impact::Impact>(Family::Impact, "impact", 8, Bus::Effects, true),
    // The first four are the cars' guns.
    spec::<weapon::Weapon>(Family::Weapon, "weapon", 11, Bus::Effects, true),
    // One for each shot, and the last for burning road.
    spec::<flight::Flight>(Family::Flight, "flight", 7, Bus::Effects, true),
    spec::<place::Place>(Family::Place, "place", 1, Bus::Effects, false),
    spec::<interface::Interface>(Family::Interface, "interface", 3, Bus::Effects, false),
    spec::<music::Music>(Family::Music, "music", 1, Bus::Music, false),
    spec::<wheel::Wheel>(Family::Wheel, "wheel", 1, Bus::Effects, true),
    spec::<tram::Tram>(Family::Tram, "tram", 1, Bus::Effects, true),
    // One for each car: its wave or its whirlpool.
    spec::<water::Water>(Family::Water, "water", 4, Bus::Effects, true),
    // The bosses.
    spec::<claw::Claw>(Family::Claw, "claw", 1, Bus::Effects, true),
    spec::<runaway::Runaway>(Family::Runaway, "runaway", 1, Bus::Effects, true),
    // Its magnet, and the horn at its mark.
    spec::<crane::Crane>(Family::Crane, "crane", 2, Bus::Effects, true),
    // Its wind, and its lightning.
    spec::<storm::Storm>(Family::Storm, "storm", 2, Bus::Effects, true),
];

/// One voice.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Voice {
    pub family: Family,
    pub index: usize,
}

pub type V3 = [f32; 3];

/// Where the director's decisions go: the mixer, or a test.
pub trait Stage {
    /// Sets a parameter of the voice. A `trigger` goes last.
    fn set(&mut self, voice: Voice, param: &'static str, value: f32);
    fn place(&mut self, voice: Voice, at: V3);
    /// Where you are and which way is ahead (level, length 1).
    fn listen(&mut self, at: V3, ahead: V3);
}
