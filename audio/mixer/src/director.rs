//! Decides what is heard: from the game's numbers once a frame, and from its events.
//!
//! **You sit behind a car.** Its engine and tyres are at a fixed level right in front of
//! you, with everything in them. All others come from where they are, quieter with the
//! distance, duller through the air, and higher when they come at you.
//!
//! **Not everything can be loud.** A close explosion pushes the engines down for a
//! moment. When all voices of a family are busy, a new sound takes the one that has the
//! least left to say, and if it is quieter itself, it isn't played.

use crate::layout::{
    arena, car_special, game_cue, game_hud, game_hud_car, game_screen, game_sound, game_sound_boss,
    game_sound_car, game_sound_crane, game_sound_of, game_sound_shot, game_sound_storm,
    game_sound_tram, game_sound_wheel, sim_boss, sim_boss_news, sim_boss_state, sim_event, sim_how,
    sim_jackpot, sim_phase, sim_shot, sim_weapon, sim_wheel_news,
};
use crate::voices::{Family, Stage, Voice, V3};
use dsp::{lerp, settle};
use flight::Kind as Fly;
use impact::Kind as Blow;
use interface::Kind as Say;
use music::Scene;
use weapon::Kind as Fire;

const CARS: usize = 4;
const SHOTS: usize = game_sound::SHOTS as usize;
/// The voice in the air that belongs to the burning road.
const FIRE: usize = SHOTS;
/// How fast sound is, m/s.
const SOUND: f32 = 343.0;
/// How far behind the car you listen, m.
const BEHIND: f32 = 2.5;
/// How far a warning pushes the engines down: 3 dB.
const WARNING: f32 = 0.3;
/// How long a blow that hurt you covers everything else, seconds.
const AFTER_A_HIT: f32 = 0.45;
/// How long it takes until the world is back after a pause or `leave`, seconds.
const RETURN: f32 = 0.25;
/// How long a match with others may stand before it gets quiet, seconds: a line that stutters
/// must not chop the sound to pieces.
const PATIENCE: f32 = 0.5;

// What a blow meets and what is under the wheels goes to the sounds as the game counts it.
const _: () = {
    assert!(Blow::Wood as u32 == game_sound_of::WOOD && road::WOOD as u32 == game_sound_of::WOOD);
    assert!(Blow::Concrete as u32 == game_sound_of::CONCRETE);
    assert!(road::CONCRETE as u32 == game_sound_of::CONCRETE);
    assert!(Blow::Metal as u32 == game_sound_of::METAL);
    assert!(road::METAL as u32 == game_sound_of::METAL);
    assert!(Blow::Sand as u32 == game_sound_of::SAND && road::SAND as u32 == game_sound_of::SAND);
    assert!(Blow::Car as u32 == game_sound_of::CAR);
    assert!(Blow::Crate as u32 == game_sound_of::CRATE);
    assert!(Blow::Barrel as u32 == game_sound_of::BARREL);
    assert!(Blow::Ball as u32 == game_sound_of::BALL);
    assert!(Blow::Bin as u32 == game_sound_of::BIN);
    assert!(Blow::Panel as u32 == game_sound_of::PANEL);
    assert!(Blow::Bumper as u32 == game_sound_of::BUMPER);
    assert!(Blow::Tyre as u32 == game_sound_of::TYRE);
};

/// What each weapon sounds like when it is fired. One that isn't here is silent: the
/// zapper has its bolt.
fn launch_of(weapon: i32) -> Option<Fire> {
    match u32::try_from(weapon).ok()? {
        sim_weapon::ROCKET => Some(Fire::Rocket),
        sim_weapon::SEEKER => Some(Fire::Seeker),
        sim_weapon::PINBALL => Some(Fire::Pinball),
        sim_weapon::GUM => Some(Fire::Gum),
        sim_weapon::REMOTE => Some(Fire::Toss),
        sim_weapon::SKYROCKET => Some(Fire::Volley),
        _ => None,
    }
}

/// And in the air.
fn flight_of(weapon: i32) -> Option<Fly> {
    match u32::try_from(weapon).ok()? {
        sim_weapon::ROCKET => Some(Fly::Rocket),
        sim_weapon::SEEKER => Some(Fly::Seeker),
        sim_weapon::PINBALL => Some(Fly::Pinball),
        sim_weapon::REMOTE => Some(Fly::Remote),
        sim_weapon::SKYROCKET => Some(Fly::Skyrocket),
        sim_shot::PIP => Some(Fly::Pip),
        sim_shot::HOOK => Some(Fly::Hook),
        sim_shot::STAR => Some(Fly::Skyrocket),
        _ => None,
    }
}

// ── The mix ─────────────────────────────────────────────────────────────────

mod level {
    pub const MY_ENGINE: f32 = 0.60;
    pub const ENGINE: f32 = 0.5;
    pub const MY_ROAD: f32 = 0.75;
    pub const ROAD: f32 = 0.8;
    pub const MY_GUN: f32 = 0.46;
    pub const GUN: f32 = 0.55;
    pub const WEAPON: f32 = 0.78;
    pub const IMPACT: f32 = 0.6;
    pub const BULLET: f32 = 0.5;
    pub const FLIGHT: f32 = 0.8;
    pub const PLACE: f32 = 0.24;
    pub const WHEEL: f32 = 0.85;
    pub const TRAM: f32 = 0.9;
    pub const CRANE: f32 = 0.9;
    /// The horn at its mark.
    pub const CRANE_WARNS: f32 = 0.65;
    pub const WATER: f32 = 0.8;
    pub const STORM: f32 = 0.36;
    pub const CHARGE: f32 = 1.3;
    pub const MY_CHARGE: f32 = 0.9;
    pub const BOLT: f32 = 1.1;
    pub const CLAW: f32 = 1.1;
    pub const RUNAWAY: f32 = 0.62;
    pub const INTERFACE: f32 = 0.8;
    pub const MUSIC: f32 = 0.7;
    pub const MUSIC_TITLE: f32 = 1.1;
    /// Of the music, while the others are waited for.
    pub const MUSIC_WAITS: f32 = 0.5;
    /// Behind the title and the results.
    pub const BACKGROUND: f32 = 0.45;
}

/// How far a sound carries: at `0` metres it has lost half (6 dB).
struct Reach(f32);
const REACH_ENGINE: Reach = Reach(9.0);
const REACH_ROAD: Reach = Reach(6.0);
/// Metres: from here on the tyres and the scraping of another car fade, and there they are
/// gone. Its landings and hops are heard as far as they carry.
const TYRES_END: (f32, f32) = (45.0, 60.0);
const REACH_GUN: Reach = Reach(16.0);
const REACH_IMPACT: Reach = Reach(13.0);
const REACH_WEAPON: Reach = Reach(18.0);
const REACH_BLAST: Reach = Reach(30.0);
const REACH_FLIGHT: Reach = Reach(11.0);
const REACH_WHEEL: Reach = Reach(26.0);
const REACH_TRAM: Reach = Reach(45.0);
/// High above, and as wide as a truck.
const REACH_CRANE: Reach = Reach(24.0);
/// The horn is for those on the mark, and for whoever wants to push somebody onto it.
const REACH_MARK: Reach = Reach(10.0);
/// Everybody hears where it is.
const REACH_CHARGE: Reach = Reach(30.0);
const REACH_BOLT: Reach = Reach(55.0);
/// Seconds: the storm is announced for so long, its lightning crackles for so long, and so
/// long before its end the howl begins to fall: whoever jumps then is not carried far.
const STORM_WARNS: f32 = 4.0;
const CRACKLES: f32 = 3.0;
const LIES_DOWN: f32 = 0.6;
/// And after so long the jaws in the bog shut (SNAPS in storm_view.c).
const MAW_SNAPS: f32 = 26.0 / 60.0;
/// The mark is lit for so long, seconds.
const CRANE_WARNS: f32 = 4.0;
/// Metres from its middle: on the mark.
const MARK_WIDE: f32 = 6.0;
/// The magnet is on so long before it grabs, seconds.
const MAGNET_KNOWS: f32 = 0.5;
const REACH_WATER: Reach = Reach(16.0);
const REACH_CLAW: Reach = Reach(18.0);
const REACH_RUNAWAY: Reach = Reach(40.0);
/// It blows its horn at you, however far away you are.
const REACH_HORN: Reach = Reach(90.0);
/// Half of its length, m: so much nearer than its middle it begins.
const RUNAWAY_HALF: f32 = 4.0;
/// The claw warns so long at most, seconds.
const CLAW_WARNS: f32 = 0.9;
/// A blow that takes so much from a car while the runaway charges is the runaway's.
const RAMS: f32 = 40.0;
/// Seconds before the tram comes in: the rails begin to sing.
const RAILS_KNOW: f32 = 4.0;
/// The Ferris wheel is big: so much nearer than its middle it begins, m.
const WHEEL_SIZE: f32 = 9.0;

// ── Vectors ─────────────────────────────────────────────────────────────────

fn sub(a: V3, b: V3) -> V3 {
    [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
}
fn add_scaled(a: V3, s: f32, b: V3) -> V3 {
    [a[0] + s * b[0], a[1] + s * b[1], a[2] + s * b[2]]
}
fn dot(a: V3, b: V3) -> f32 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}
fn length(a: V3) -> f32 {
    dot(a, a).sqrt()
}
fn v3(x: &[f32]) -> V3 {
    [x[0], x[1], x[2]]
}

/// An event of the game: what a cue carries.
#[derive(Clone, Copy, Debug, Default)]
pub struct Cue {
    /// sim_event_type
    pub kind: u32,
    pub value: f32,
    pub at: V3,
    /// GAME_CUE_*
    pub more: [f32; 6],
}

impl Cue {
    fn car(&self) -> i32 {
        self.more[game_cue::CAR as usize] as i32
    }
    fn other(&self) -> i32 {
        self.more[game_cue::OTHER as usize] as i32
    }
    fn normal(&self) -> V3 {
        v3(&self.more[game_cue::NORMAL as usize..])
    }
    fn made_of(&self) -> i32 {
        self.more[game_cue::MADE_OF as usize] as i32
    }
}

/// A voice that plays one sound after the other.
#[derive(Clone, Copy, Default)]
struct Slot {
    count: f32,
    until: f32,
    loud: f32,
}

#[derive(Clone, Copy, Default)]
struct Shot {
    slot: i32, // of the game, plus one; 0: free
    seen: bool,
}

pub struct Director {
    now: f32,
    match_: f32,
    arena: u32,
    screen: u32,
    me: usize,
    watched: usize,
    ear: V3,
    ahead: V3,
    ear_velocity: V3,
    /// Of everything that only lasts in the world, like engines: 0 in a pause, and then it
    /// comes back softly.
    world: f32,
    /// Of what happens in it. A shot is one sound: begun softly, it would stay too quiet. A
    /// voice that plays both gets this one, and `softly` for what lasts.
    events: f32,
    softly: f32,
    /// When it came back after `leave`, if it did.
    back: Option<f32>,
    /// And after a pause.
    resumed: Option<f32>,
    /// A pause, or a match with others that has stood for too long.
    paused: bool,
    /// Since when it stands.
    stands: Option<f32>,
    /// How far the music has gone back for that, 0 .. 1.
    waits: f32,
    /// How far a blast has pushed the engines down.
    pressed: f32,
    /// How far the music steps back for something that matters more.
    bows: f32,
    /// Which tune it is: another one for every match.
    tune: f32,
    impacts: [Slot; 8],
    weapons: [Slot; 11],
    /// What you do, what the game tells you, and the slot machine.
    words: [Slot; 3],
    shots: [Shot; SHOTS],
    lands: [f32; CARS],
    hops: [f32; CARS],
    /// When each car last hit something, and how hard.
    hits: [(f32, f32); CARS],
    prop_hit: (f32, f32),
    /// How often the people who watch had something to shout about.
    cheers: f32,
    /// The best of what they saw since the last block, `joy` and `much`: it hears one of them.
    seen: Option<(f32, f32)>,
    /// The same for what came off a car: a panel, a bumper, a wheel.
    piece_hits: [(f32, f32); 3],
    /// Where the last bolt ended, when, and how many jumps it had made.
    bolt: (V3, f32, u32),
    /// What each car holds: 1 is the chain of a wrecking ball, 0 a rope.
    chain: [f32; CARS],
    /// When each ball last hit something, and how hard.
    balls: [(f32, f32); CARS],
    bullet: [f32; CARS],
    /// Where each car is, and how fast.
    moves: [(V3, V3); CARS],
    /// The car you watch is in the air.
    flies: bool,
    /// Whether each car still drove, and when it last fell into the sea.
    drove: [bool; CARS],
    splash: [f32; CARS],
    /// Where each car's wave or whirlpool started.
    water_at: [Option<V3>; CARS],
    /// And how far it was.
    water_was: [f32; CARS],
    /// Where the Ferris wheel is or was, and how often each of its news came.
    wheel_at: V3,
    wheel_news: [f32; 5],
    stills: f32,
    /// Where the crane's magnet was, and how fast; its mark, as the last event had it; what it
    /// held; and how often it grabbed and dropped.
    magnet: Option<(V3, V3)>,
    mark: Option<V3>,
    holds: f32,
    crane_news: [f32; 2],
    /// Whom the lightning is on (GAME_SOUND_STORM_ON), if it crackles; how often it went over to
    /// somebody else, and how often it struck; and where it did last.
    charged: Option<f32>,
    storm_news: [f32; 2],
    struck: V3,
    /// Which boss is here, whether it charges, and how often each of its news came.
    boss: u32,
    charges: bool,
    boss_news: [f32; 6],
    // What the interface has said already.
    count: i32,
    hot: bool,
    low: u8,
    threat: bool,
    threat_at: f32,
    /// When to say that there is little health left.
    low_at: Option<f32>,
    leads: i32,
    lead_at: f32,
    over: bool,
}

const GUNS: usize = 4;
const MUSIC: Voice = Voice {
    family: Family::Music,
    index: 0,
};
const PLACE: Voice = Voice {
    family: Family::Place,
    index: 0,
};
const WHEEL: Voice = Voice {
    family: Family::Wheel,
    index: 0,
};
const MAGNET: Voice = Voice {
    family: Family::Crane,
    index: 0,
};
const MARK: Voice = Voice {
    family: Family::Crane,
    index: 1,
};
const WIND: Voice = Voice {
    family: Family::Storm,
    index: 0,
};
const BOLT: Voice = Voice {
    family: Family::Storm,
    index: 1,
};
const TRAM: Voice = Voice {
    family: Family::Tram,
    index: 0,
};
const CLAW: Voice = Voice {
    family: Family::Claw,
    index: 0,
};
const RUNAWAY: Voice = Voice {
    family: Family::Runaway,
    index: 0,
};
/// Seconds: points count double, and the music knows it.
const LAST_MINUTE: f32 = crate::layout::sim_points::DOUBLE_FOR as f32;
/// The slot machine's among the interface's voices.
const MACHINE: usize = 2;

impl Default for Director {
    fn default() -> Self {
        Director {
            now: 0.0,
            match_: -1.0,
            arena: 0,
            screen: game_screen::TITLE,
            me: 0,
            watched: 0,
            ear: [0.0; 3],
            ahead: [0.0, 0.0, 1.0],
            ear_velocity: [0.0; 3],
            world: 0.0,
            events: 0.0,
            softly: 0.0,
            back: Some(-RETURN),
            resumed: Some(-RETURN),
            paused: false,
            stands: None,
            waits: 0.0,
            pressed: 0.0,
            bows: 0.0,
            tune: 0.0,
            impacts: Default::default(),
            weapons: Default::default(),
            words: Default::default(),
            shots: Default::default(),
            lands: [0.0; CARS],
            hops: [0.0; CARS],
            hits: [(-1.0, 0.0); CARS],
            prop_hit: (-1.0, 0.0),
            cheers: 0.0,
            seen: None,
            piece_hits: [(-1.0, 0.0); 3],
            bolt: ([0.0; 3], -1.0, 0),
            chain: [0.0; CARS],
            balls: [(-1.0, 0.0); CARS],
            bullet: [-1.0; CARS],
            moves: [([0.0; 3], [0.0; 3]); CARS],
            flies: false,
            drove: [false; CARS],
            splash: [-10.0; CARS],
            water_at: [None; CARS],
            water_was: [0.0; CARS],
            wheel_at: [0.0; 3],
            wheel_news: [0.0; 5],
            stills: 0.0,
            magnet: None,
            mark: None,
            holds: 0.0,
            crane_news: [0.0; 2],
            charged: None,
            storm_news: [0.0; 2],
            struck: [0.0; 3],
            boss: 0,
            charges: false,
            boss_news: [0.0; 6],
            count: 0,
            hot: false,
            low: 0,
            threat: false,
            threat_at: -10.0,
            low_at: None,
            leads: -1,
            lead_at: -10.0,
            over: false,
        }
    }
}

impl Director {
    /// The car the camera follows.
    pub fn watched(&self) -> usize {
        self.watched
    }

    // ── Once a frame ────────────────────────────────────────────────────────

    /// `hud`: all the game's numbers. `now`: seconds, on a clock of the page's own.
    pub fn frame(&mut self, stage: &mut impl Stage, hud: &[f32], now: f32) {
        if hud.len() < game_hud::COUNT as usize {
            return;
        }
        let dt = (now - self.now).clamp(0.0, 0.1);
        self.now = now;
        let get = |i: u32| hud[i as usize];
        if get(game_hud::MATCH) != self.match_ {
            self.match_ = get(game_hud::MATCH);
            // Only what is played gets another tune. The title counts a new match for every car
            // one looks at.
            if get(game_hud::SCREEN) as u32 == game_screen::PLAY || self.tune == 0.0 {
                // When you started it is as good as dice.
                self.tune = (self.match_ * 7919.0 + now * 1000.0)
                    .floor()
                    .rem_euclid(1.0e6);
            }
            self.forget(stage);
            // What the interface said, it said of the old one.
            self.count = 0;
            self.hot = false;
            self.low = 0;
            self.low_at = None;
            self.threat = false;
            self.leads = -1;
            self.over = false;
        }
        self.screen = get(game_hud::SCREEN) as u32;
        if hud[(game_hud::SOUND + game_sound::WAITS) as usize] > 0.5 {
            self.stands.get_or_insert(now);
        } else {
            self.stands = None;
        }
        let waits = self.stands.is_some_and(|since| now - since >= PATIENCE);
        let to = if waits { dt / RETURN } else { -dt / RETURN };
        self.waits = (self.waits + to).clamp(0.0, 1.0);
        let paused = waits || self.screen == game_screen::PAUSED;
        if paused && !self.paused {
            self.hush(stage); // what still rings would ring on
        }
        self.paused = paused;
        self.me = (get(game_hud::ME).max(0.0) as usize).min(CARS - 1);
        let sound = &hud[game_hud::SOUND as usize..];
        let since = |start: &mut Option<f32>| {
            let since = now - *start.get_or_insert(now);
            (since / RETURN).min(1.0)
        };
        let back = since(&mut self.back);
        let resumed = since(&mut self.resumed);
        if paused {
            self.resumed = None;
        }
        self.events = back
            * match self.screen {
                _ if paused => 0.0,
                game_screen::PLAY => 1.0,
                _ => level::BACKGROUND,
            };
        self.softly = resumed;
        self.world = self.events * resumed;
        self.pressed = settle(self.pressed * (-dt / 0.22).exp());
        self.bows = settle(self.bows * (-dt / 0.4).exp());
        self.arena = sound[game_sound::ARENA as usize] as u32;
        self.listen(stage, sound);
        for car in 0..CARS {
            let health = hud[(game_hud::CARS
                + car as u32 * game_hud_car::SIZE
                + game_hud_car::HEALTH) as usize];
            self.car(
                stage,
                car,
                &sound[(game_sound::CARS + car as u32 * game_sound_car::SIZE) as usize..],
                health,
            );
        }
        self.fly(stage, &sound[game_sound::SHOT as usize..]);
        self.burn(stage, &sound[game_sound::FIRE as usize..]);
        self.roll(stage, &sound[game_sound::WHEEL as usize..]);
        let own = &sound[game_sound::TRAM as usize..];
        match self.arena {
            arena::DRYDOCK => self.swing(stage, own, dt),
            arena::GLADEPORT => self.storm(stage, own),
            _ => self.pass(stage, own),
        }
        self.boss(stage, hud, &sound[game_sound::BOSS as usize..]);
        self.ambience(stage);
        self.music(stage, hud);
        if self.screen == game_screen::PLAY && !paused {
            self.warn(stage, hud);
        }
        let over = self.screen == game_screen::RESULTS;
        if over && !self.over {
            let won = get(game_hud::LEADER) as i32 == self.me as i32;
            self.say(stage, if won { Say::Won } else { Say::Lost }, 1.0);
        }
        self.over = over;
    }

    /// Nobody listens any more, or the game is gone: silence, until the next frame. The world
    /// then comes back softly: that frame may still be from before a pause. What the
    /// interface has said, it doesn't say again.
    pub fn leave(&mut self, stage: &mut impl Stage) {
        self.forget(stage);
        for (family, count) in [
            (Family::Flight, SHOTS + 1),
            (Family::Interface, self.words.len()),
        ] {
            for index in 0..count {
                stage.set(Voice { family, index }, "gain", 0.0);
            }
        }
        stage.set(MUSIC, "gain", 0.0);
        stage.set(WHEEL, "gain", 0.0);
        stage.set(TRAM, "gain", 0.0);
        stage.set(MAGNET, "gain", 0.0);
        stage.set(MARK, "gain", 0.0);
        stage.set(WIND, "gain", 0.0);
        stage.set(BOLT, "gain", 0.0);
        stage.set(CLAW, "gain", 0.0);
        stage.set(RUNAWAY, "gain", 0.0);
        self.world = 0.0;
        self.events = 0.0;
        self.back = None;
    }

    /// What is left of the match in the world stops.
    fn forget(&mut self, stage: &mut impl Stage) {
        self.hush(stage);
        for index in 0..SHOTS + 1 {
            stage.set(
                Voice {
                    family: Family::Flight,
                    index,
                },
                "live",
                0.0,
            );
        }
        for index in 0..CARS {
            stage.set(
                Voice {
                    family: Family::Engine,
                    index,
                },
                "gain",
                0.0,
            );
            stage.set(
                Voice {
                    family: Family::Road,
                    index,
                },
                "gain",
                0.0,
            );
        }
        stage.set(
            Voice {
                family: Family::Place,
                index: 0,
            },
            "gain",
            0.0,
        );
        self.mark = None;
        self.shots = Default::default();
        self.hits = [(-1.0, 0.0); CARS];
        self.bullet = [-1.0; CARS];
        self.drove = [false; CARS];
        self.splash = [-10.0; CARS];
        self.pressed = 0.0;
    }

    /// Blows and explosions stop at once.
    fn hush(&mut self, stage: &mut impl Stage) {
        for (family, count) in [
            (Family::Impact, self.impacts.len()),
            (Family::Weapon, self.weapons.len()),
        ] {
            for index in 0..count {
                stage.set(Voice { family, index }, "gain", 0.0);
            }
        }
        // Its reels would go on clicking.
        let machine = Voice {
            family: Family::Interface,
            index: MACHINE,
        };
        stage.set(machine, "gain", 0.0);
        self.stills += 1.0;
        stage.set(WHEEL, "still", self.stills);
        stage.set(WHEEL, "rolls", 0.0);
        stage.set(TRAM, "still", self.stills);
        for param in ["bell", "comes", "rolls"] {
            stage.set(TRAM, param, 0.0);
        }
        for param in ["runs", "lifts", "live", "holds"] {
            stage.set(MAGNET, param, 0.0);
        }
        stage.set(MAGNET, "still", self.stills);
        stage.set(MARK, "warns", 0.0);
        stage.set(MARK, "still", self.stills);
        self.magnet = None;
        self.holds = 0.0;
        for param in ["wind", "howls", "carries"] {
            stage.set(WIND, param, 0.0);
        }
        stage.set(WIND, "still", self.stills);
        stage.set(BOLT, "charge", 0.0);
        stage.set(BOLT, "still", self.stills);
        self.charged = None;
        self.no_boss(stage);
        for index in 0..CARS {
            let water = Voice {
                family: Family::Water,
                index,
            };
            stage.set(water, "still", self.stills);
            stage.set(water, "wave", 0.0);
            stage.set(water, "pool", 0.0);
        }
        // The triggers go on counting: a worklet hears a change, not a number.
        for slot in self.impacts.iter_mut().chain(self.weapons.iter_mut()) {
            slot.until = 0.0;
        }
    }

    fn listen(&mut self, stage: &mut impl Stage, sound: &[f32]) {
        let eye = v3(&sound[game_sound::EYE as usize..]);
        let target = v3(&sound[game_sound::TARGET as usize..]);
        self.watched = (sound[game_sound::WATCHED as usize].max(0.0) as usize).min(CARS - 1);
        let look = sub(target, eye);
        let level = [look[0], 0.0, look[2]];
        let far = length(level);
        if far > 0.01 {
            self.ahead = [level[0] / far, 0.0, level[2] / far];
        }
        let car =
            &sound[(game_sound::CARS + self.watched as u32 * game_sound_car::SIZE) as usize..];
        self.ear_velocity = v3(&car[game_sound_car::VELOCITY as usize..]);
        // At the car, not at the camera: what is beside the car is beside you.
        self.ear = add_scaled(target, -far.min(BEHIND), self.ahead);
        stage.listen(self.ear, self.ahead);
    }

    /// How loud, how dull and how much higher something is from there.
    fn hear(&self, at: V3, velocity: V3, reach: &Reach) -> (f32, f32, f32) {
        let to = sub(at, self.ear);
        let far = length(to);
        let gain = reach.0 / (reach.0 + far);
        // Behind you the ears hear less of the highs.
        let behind = if far > 1.0 {
            (-dot(to, self.ahead) / far).max(0.0)
        } else {
            0.0
        };
        let air = (far / 160.0 + 0.10 * behind).min(1.0);
        let doppler = if far > 0.5 {
            let away = dot(sub(velocity, self.ear_velocity), to) / far;
            (SOUND / (SOUND + away)).clamp(0.6, 1.7)
        } else {
            1.0
        };
        (gain, air, doppler)
    }

    fn car(&mut self, stage: &mut impl Stage, index: usize, car: &[f32], health: f32) {
        let get = |i: u32| car[i as usize];
        let at = v3(car);
        self.water(stage, index, get(game_sound_car::WATER), at);
        let velocity = v3(&car[game_sound_car::VELOCITY as usize..]);
        self.moves[index] = (at, velocity);
        let mine = index == self.watched;
        let alive = health > 0.0;
        if mine {
            self.flies = alive && get(game_sound_car::WHEELS) <= 0.0;
        }
        let engines = self.world * (1.0 - self.pressed);

        let engine = Voice {
            family: Family::Engine,
            index,
        };
        let road = Voice {
            family: Family::Road,
            index,
        };
        // Where it will be when it is heard.
        let soon = if mine {
            add_scaled(self.ear, BEHIND, self.ahead)
        } else {
            add_scaled(at, 0.03, velocity)
        };
        stage.place(engine, soon);
        stage.place(road, soon);
        let near = if mine { 1.0 } else { 0.0 };
        let (gain, air, doppler) = if mine {
            (level::MY_ENGINE, 0.0, 1.0)
        } else {
            let (g, a, d) = self.hear(at, velocity, &REACH_ENGINE);
            (level::ENGINE * g, a, d)
        };
        stage.set(engine, "car", get(game_sound_car::KIND));
        stage.set(engine, "wheel", get(game_sound_car::TREAD));
        stage.set(engine, "throttle", get(game_sound_car::DRIVE));
        stage.set(engine, "turbo", get(game_sound_car::BOOST));
        stage.set(engine, "ground", get(game_sound_car::WHEELS));
        stage.set(engine, "health", health);
        stage.set(engine, "near", near);
        stage.set(engine, "doppler", doppler);
        stage.set(engine, "air", air);
        stage.set(engine, "gain", gain * engines);
        stage.set(engine, "horn", get(game_sound_car::HORN));
        stage.set(engine, "alive", if alive { 1.0 } else { 0.0 });

        let gain = if mine {
            level::MY_ROAD
        } else {
            level::ROAD * self.hear(at, velocity, &REACH_ROAD).0
        };
        // Far away its engine mostly covers the tyres. What comes down there is still heard.
        let far = length(sub(at, self.ear));
        let tyres = if mine {
            1.0
        } else {
            1.0 - dsp::smooth(far, TYRES_END.0, TYRES_END.1)
        };
        let speed = (velocity[0] * velocity[0] + velocity[2] * velocity[2]).sqrt();
        let on = get(game_sound_car::SCRAPE_ON) as u32;
        // A car is of metal; what lies around, mostly of wood.
        let on = match on {
            game_sound_of::CAR | game_sound_of::BARREL | game_sound_of::BIN => game_sound_of::METAL,
            game_sound_of::CRATE | game_sound_of::BALL => game_sound_of::WOOD,
            surface => surface,
        };
        // The wheels turn a little faster than the ground whenever they push.
        let spinning =
            (get(game_sound_car::TREAD).abs() - get(game_sound_car::SPEED).abs() - 1.0).max(0.0);
        stage.set(road, "speed", if alive { speed } else { 0.0 });
        stage.set(road, "car", get(game_sound_car::KIND));
        stage.set(road, "spinning", spinning);
        stage.set(road, "slip_front", get(game_sound_car::SLIP_FRONT));
        stage.set(road, "slip_back", get(game_sound_car::SLIP_BACK));
        stage.set(road, "ground", get(game_sound_car::WHEELS));
        stage.set(road, "surface", get(game_sound_car::SURFACE));
        stage.set(road, "scrape", get(game_sound_car::SCRAPE));
        stage.set(road, "scrape_on", on as f32);
        stage.set(road, "near", near);
        stage.set(road, "doppler", doppler);
        stage.set(road, "air", air);
        // It also plays the landings.
        stage.set(road, "tyres", tyres * self.softly);
        stage.set(road, "gain", gain * self.events);

        // The splash hangs on this and not on SIM_EVENT_WRECK, which comes late when others
        // play too: it waits until all agree. If they take the fall back and it happens
        // again, it was the same one.
        let sunk = get(game_sound_car::SUNK) > 0.5;
        if sunk && self.drove[index] && self.events > 0.0 && self.now - self.splash[index] > 2.0 {
            self.splash[index] = self.now;
            let into = if self.arena == arena::GLADEPORT {
                Fire::Bog
            } else {
                Fire::Splash
            };
            self.fire(stage, into, 1.0, at, mine, &REACH_BLAST);
        }
        self.drove[index] = alive;
    }

    fn fly(&mut self, stage: &mut impl Stage, numbers: &[f32]) {
        for shot in self.shots.iter_mut() {
            shot.seen = false;
        }
        for shot in numbers.chunks(game_sound_shot::SIZE as usize).take(SHOTS) {
            let kind = shot[game_sound_shot::KIND as usize];
            if kind < 1.0 {
                break;
            }
            let Some(kind) = flight_of(kind as i32 - 1) else {
                continue;
            };
            // Each keeps its voice as long as it flies.
            let slot = shot[game_sound_shot::SLOT as usize] as i32 + 1;
            let known = self.shots.iter().position(|s| s.slot == slot);
            let free = || self.shots.iter().position(|s| s.slot == 0);
            let Some(index) = known.or_else(free) else {
                continue;
            };
            self.shots[index] = Shot { slot, seen: true };
            let at = v3(&shot[game_sound_shot::AT as usize..]);
            let velocity = v3(&shot[game_sound_shot::VELOCITY as usize..]);
            let (gain, air, doppler) = self.hear(at, velocity, &REACH_FLIGHT);
            let voice = Voice {
                family: Family::Flight,
                index,
            };
            stage.place(voice, add_scaled(at, 0.03, velocity));
            stage.set(voice, "kind", kind as u32 as f32);
            let close = if kind == Fly::Skyrocket {
                // From climbing to coming down, as fast as they do.
                ((19.0 - velocity[1]) / 38.0).clamp(0.0, 1.0)
            } else {
                shot[game_sound_shot::CLOSE as usize]
            };
            stage.set(voice, "close", close);
            stage.set(voice, "doppler", doppler);
            stage.set(voice, "air", air);
            stage.set(voice, "gain", gain * level::FLIGHT * self.world);
            stage.set(voice, "live", 1.0);
        }
        for (index, shot) in self.shots.iter_mut().enumerate() {
            if !shot.seen && shot.slot != 0 {
                shot.slot = 0;
                stage.set(
                    Voice {
                        family: Family::Flight,
                        index,
                    },
                    "live",
                    0.0,
                );
            }
        }
    }

    fn burn(&mut self, stage: &mut impl Stage, fire: &[f32]) {
        let voice = Voice {
            family: Family::Flight,
            index: FIRE,
        };
        let much = fire[3];
        stage.set(voice, "live", if much > 0.0 { 1.0 } else { 0.0 });
        if much <= 0.0 {
            return;
        }
        let at = v3(fire);
        let (gain, air, _) = self.hear(at, [0.0; 3], &REACH_FLIGHT);
        stage.place(voice, at);
        stage.set(voice, "kind", Fly::Fire as u32 as f32);
        stage.set(voice, "close", much);
        stage.set(voice, "air", air);
        stage.set(voice, "gain", gain * level::FLIGHT * self.world);
    }

    /// The Ferris wheel, hanging or loose.
    fn roll(&mut self, stage: &mut impl Stage, wheel: &[f32]) {
        let get = |i: u32| wheel[i as usize];
        // When it is gone, its splash is still where it was.
        let at = v3(&wheel[game_sound_wheel::AT as usize..]);
        if get(game_sound_wheel::THERE) > 0.5 && at.iter().all(|x| x.is_finite()) {
            self.wheel_at = at;
        }
        let to = sub(self.wheel_at, self.ear);
        let far = length(to);
        let near = add_scaled(self.ear, (1.0 - WHEEL_SIZE / far.max(0.1)).max(0.0), to);
        let (gain, air, _) = self.hear(near, [0.0; 3], &REACH_WHEEL);
        let fast = get(game_sound_wheel::ROLLS);
        stage.place(WHEEL, self.wheel_at);
        // It gets going by itself, in the voice.
        stage.set(WHEEL, "rolls", if self.world > 0.0 { fast } else { 0.0 });
        stage.set(WHEEL, "air", air);
        stage.set(WHEEL, "gain", gain * level::WHEEL * self.events);
        // The band makes room for it while it is close.
        let close = 1.0 - dsp::ramp(far, 20.0, 55.0);
        self.bows = self.bows.max(0.7 * close * dsp::ramp(fast, 2.0, 10.0));
    }

    /// What there is to say about it.
    fn wheel(&mut self, stage: &mut impl Stage, cue: &Cue) {
        let Some(news) = usize::try_from(cue.other())
            .ok()
            .filter(|i| *i < self.wheel_news.len())
        else {
            return;
        };
        let (number, trigger, press) = match news as u32 {
            sim_wheel_news::HURT => ("left", "ping", 0.0),
            sim_wheel_news::BREAKS => ("lasts", "groan", 0.0),
            sim_wheel_news::LANDS => ("force", "land", 0.6),
            sim_wheel_news::CRASHES => ("force", "crash", 0.5),
            _ => ("force", "splash", 0.2),
        };
        self.wheel_news[news] += 1.0;
        stage.set(WHEEL, number, cue.value);
        stage.set(WHEEL, trigger, self.wheel_news[news]);
        let far = length(sub(cue.at, self.ear));
        let press = press * dsp::ramp(cue.value, 1.0, 12.0) * (1.0 - far / 60.0).max(0.0);
        self.pressed = self.pressed.max(press);
        if news as u32 != sim_wheel_news::HURT {
            self.bows = self.bows.max(0.8);
        }
    }

    /// A car's wave: how far from its middle, m. Or its whirlpool: below 0, and -1 is when it
    /// bursts.
    fn water(&mut self, stage: &mut impl Stage, index: usize, water: f32, car: V3) {
        let voice = Voice {
            family: Family::Water,
            index,
        };
        // Over, or already the next one: nobody may have seen the end of the last.
        let goes_on = water.abs() >= 0.5 * self.water_was[index].abs();
        if water == 0.0 || !goes_on {
            self.water_at[index] = None;
        }
        self.water_was[index] = water;
        let there = self.world > 0.0;
        let (wave, pool) = (there && water > 0.0, there && water < 0.0);
        if wave || pool {
            // The ring around its middle is nearest to you where you look from the middle.
            // The event says where it began. If that was lost, it was where the car is now.
            let middle = *self.water_at[index].get_or_insert(car);
            let to = sub(self.ear, middle);
            let to = [to[0], 0.0, to[2]];
            let far = length(to);
            let at = if far > 0.1 {
                add_scaled(middle, water.max(0.0) / far, to)
            } else {
                middle
            };
            let (gain, air, _) = self.hear(at, [0.0; 3], &REACH_WATER);
            stage.place(voice, at);
            stage.set(voice, "air", air);
            stage.set(voice, "gain", gain * level::WATER * self.world);
        }
        // It runs flat on its way, as what it does to a car gets less.
        let high = 1.0 - 0.5 * dsp::ramp(water, 0.0, 32.0);
        stage.set(voice, "wave", if wave { high } else { 0.0 });
        stage.set(voice, "pool", if pool { -water } else { 0.0 });
    }

    /// The tram, from its bell to its last axle. All of it follows from where it is: no
    /// event has to arrive for it.
    fn pass(&mut self, stage: &mut impl Stage, tram: &[f32]) {
        let get = |i: u32| tram[i as usize];
        let (speed, until) = (get(game_sound_tram::SPEED), get(game_sound_tram::UNTIL));
        let coming = speed != 0.0 && until > 0.0;
        let inside = speed != 0.0 && until <= 0.0;
        // It is long: you hear what is nearest of it. Before that, the gate.
        let (nose, tail) = (get(game_sound_tram::NOSE), get(game_sound_tram::TAIL));
        let x = if inside {
            self.ear[0].clamp(nose.min(tail), nose.max(tail))
        } else {
            get(game_sound_tram::GATE)
        };
        let runs = coming || inside;
        if runs && self.events > 0.0 {
            let at = [x, 1.5, 0.0];
            let velocity = [if inside { speed } else { 0.0 }, 0.0, 0.0];
            let (gain, air, doppler) = self.hear(at, velocity, &REACH_TRAM);
            stage.place(TRAM, add_scaled(at, 0.03, velocity));
            stage.set(TRAM, "into", -until);
            stage.set(TRAM, "air", air);
            stage.set(TRAM, "doppler", doppler);
            // Its bell and its horn are warnings, at once. Its roar comes softly by itself.
            stage.set(TRAM, "gain", gain * level::TRAM * self.events);
            if inside {
                let far = length(sub(at, self.ear));
                self.bows = self.bows.max(0.6 * (1.0 - dsp::ramp(far, 10.0, 40.0)));
            }
        }
        let on = |yes: bool| f32::from(yes && self.events > 0.0);
        let comes = if inside {
            1.0
        } else {
            1.0 - until / RAILS_KNOW
        };
        stage.set(TRAM, "bell", on(coming));
        stage.set(TRAM, "comes", on(runs) * comes.max(0.0));
        stage.set(TRAM, "rolls", on(inside) * speed.abs());
    }

    /// The Drydock's crane: how fast its motors turn follows from where the magnet is.
    fn swing(&mut self, stage: &mut impl Stage, crane: &[f32], dt: f32) {
        let at = v3(&crane[game_sound_crane::AT as usize..]);
        let until = crane[game_sound_crane::UNTIL as usize];
        let holds = crane[game_sound_crane::HOLDS as usize];
        let (was, mut velocity) = self.magnet.unwrap_or((at, [0.0; 3]));
        // The match moves in steps and the page in frames: never quite as many as it should.
        // On a fast screen two frames can come at the same time: the way counts with the next.
        let mut from = was;
        if dt > 0.0 {
            let k = 1.0 - (-dt / 0.05).exp();
            for (v, way) in velocity.iter_mut().zip(sub(at, was)) {
                *v = settle(*v + k * (way / dt - *v));
            }
            from = at;
        }
        let paused = self.events <= 0.0;
        self.magnet = (!paused).then_some((from, velocity));
        let on = |x: f32| if paused { 0.0 } else { x };

        let (gain, air, doppler) = self.hear(at, velocity, &REACH_CRANE);
        stage.place(MAGNET, at);
        stage.set(MAGNET, "air", air);
        stage.set(MAGNET, "doppler", doppler);
        stage.set(MAGNET, "gain", gain * level::CRANE * self.events);
        stage.set(MAGNET, "runs", on(velocity[0].hypot(velocity[2])));
        stage.set(MAGNET, "lifts", on(velocity[1]));
        let live = holds > 0.0 || (until > 0.0 && until < MAGNET_KNOWS);
        stage.set(MAGNET, "live", on(f32::from(live)));
        stage.set(MAGNET, "holds", on(f32::from(holds > 1.0)));
        if holds < self.holds && !paused {
            self.crane_news[1] += 1.0;
            stage.set(MAGNET, "drop", self.crane_news[1]);
        }
        self.holds = on(holds);

        // Until an event says where the mark is: under the magnet.
        let mark = self.mark.unwrap_or([at[0], 0.0, at[2]]);
        let (gain, air, doppler) = self.hear(mark, [0.0; 3], &REACH_MARK);
        stage.place(MARK, mark);
        stage.set(MARK, "air", air);
        stage.set(MARK, "doppler", doppler);
        stage.set(MARK, "gain", gain * level::CRANE_WARNS * self.events);
        let warns = until > 0.0;
        let near = (1.0 - until / CRANE_WARNS).clamp(0.01, 1.0);
        stage.set(MARK, "warns", on(if warns { near } else { 0.0 }));
        let to = sub(mark, self.ear);
        if warns && !paused && to[0].hypot(to[2]) < MARK_WIDE {
            self.pressed = self.pressed.max(WARNING);
            self.bows = self.bows.max(0.6);
        }
    }

    fn grab(&mut self, stage: &mut impl Stage, cue: &Cue) {
        if self.magnet.is_none() {
            return;
        }
        self.crane_news[0] += 1.0;
        let catch = cue.car() >= 0;
        stage.set(MAGNET, "catch", f32::from(catch));
        stage.set(MAGNET, "grab", self.crane_news[0]);
        if cue.car() == self.watched as i32 {
            self.bows = self.bows.max(0.8);
        }
    }

    fn no_boss(&self, stage: &mut impl Stage) {
        for param in ["runs", "lifts", "load", "warn"] {
            stage.set(CLAW, param, 0.0);
        }
        for param in ["rolls", "looks", "locks", "charges"] {
            stage.set(RUNAWAY, param, 0.0);
        }
        stage.set(CLAW, "still", self.stills);
        stage.set(RUNAWAY, "still", self.stills);
    }

    /// The boss at the end of a stage: what it does now, and when it strikes. Its blows are news.
    fn boss(&mut self, stage: &mut impl Stage, hud: &[f32], boss: &[f32]) {
        let get = |i: u32| boss[i as usize];
        let here = if hud[game_hud::BOSS_HERE as usize] > 0.5 {
            hud[game_hud::BOSS as usize] as u32
        } else {
            0
        };
        if here != self.boss {
            self.no_boss(stage);
            self.boss = here;
        }
        self.charges = false;
        if self.boss == 0 {
            return;
        }
        let there = self.events > 0.0;
        let on = |yes: bool| f32::from(yes && there);
        let state = get(game_sound_boss::STATE) as u32;
        let left = get(game_sound_boss::LEFT);
        let hurt = hud[game_hud::BOSS_HIT as usize];
        let at = v3(&boss[game_sound_boss::AT as usize..]);
        let velocity = v3(&boss[game_sound_boss::VELOCITY as usize..]);
        let along = length([velocity[0], 0.0, velocity[2]]);
        if self.boss == sim_boss::CLAW {
            let (gain, air, doppler) = self.hear(at, velocity, &REACH_CLAW);
            let holds = [sim_boss_state::LIFTS, sim_boss_state::CARRIES].contains(&state);
            let warns = if left > 0.0 {
                (1.0 - left / CLAW_WARNS).clamp(0.01, 1.0)
            } else {
                0.0
            };
            stage.place(CLAW, at);
            stage.set(CLAW, "air", air);
            stage.set(CLAW, "doppler", doppler);
            stage.set(CLAW, "gain", gain * level::CLAW * self.events);
            stage.set(CLAW, "worn", hurt);
            stage.set(CLAW, "load", on(holds));
            stage.set(CLAW, "runs", on(true) * along);
            stage.set(CLAW, "lifts", on(true) * velocity[1]);
            stage.set(CLAW, "warn", on(true) * warns);
            if warns > 0.0 && there {
                self.pressed = self.pressed.max(WARNING);
            }
        } else if self.boss == sim_boss::RUNAWAY {
            // It is long: what is nearest of it counts.
            let to = sub(at, self.ear);
            let near = (1.0 - RUNAWAY_HALF / length(to).max(0.1)).max(0.0);
            let (aims, locks) = (state == sim_boss_state::AIMS, left > 0.0);
            let reach = if locks { &REACH_HORN } else { &REACH_RUNAWAY };
            let (gain, air, doppler) = self.hear(add_scaled(self.ear, near, to), velocity, reach);
            self.charges = state == sim_boss_state::CHARGES;
            stage.place(RUNAWAY, at);
            stage.set(RUNAWAY, "air", air);
            stage.set(RUNAWAY, "doppler", doppler);
            stage.set(RUNAWAY, "gain", gain * level::RUNAWAY * self.events);
            stage.set(RUNAWAY, "worn", hurt);
            stage.set(RUNAWAY, "rolls", on(true) * along);
            stage.set(RUNAWAY, "looks", on(aims && !locks));
            stage.set(RUNAWAY, "locks", on(locks));
            stage.set(RUNAWAY, "charges", on(self.charges));
            // Now or never: everything else steps back.
            if locks && there {
                self.pressed = self.pressed.max(0.7);
                self.bows = 1.0;
            } else if self.charges && there {
                self.bows = self.bows.max(0.7);
            }
        }
    }

    /// What there is to say about it.
    fn boss_says(&mut self, stage: &mut impl Stage, cue: &Cue) {
        let claw = self.boss == sim_boss::CLAW;
        let (voice, trigger, press) = match (u32::try_from(cue.other()), claw) {
            (Ok(sim_boss_news::SLAMS), true) => (CLAW, "slam", 0.5),
            (Ok(sim_boss_news::DROPS), true) => (CLAW, "drop", 0.0),
            (Ok(sim_boss_news::HURT), true) => (CLAW, "press", 0.3),
            (Ok(sim_boss_news::FALLS), true) => (CLAW, "tilt", 0.6),
            _ if self.boss == 0 => return,
            (Ok(sim_boss_news::SLAMS), false) => (RUNAWAY, "slam", 0.6),
            (Ok(sim_boss_news::HURT), false) => (RUNAWAY, "hurt", 0.6),
            (Ok(sim_boss_news::FALLS), false) => (RUNAWAY, "falls", 0.6),
            _ => return,
        };
        let news = cue.other() as usize;
        self.boss_news[news] += 1.0;
        if trigger == "press" {
            stage.set(CLAW, "worn", cue.value);
        }
        stage.set(voice, trigger, self.boss_news[news]);
        if news == sim_boss_news::FALLS as usize {
            // On the title it is only something to see.
            let play = self.screen == game_screen::PLAY;
            self.crowd(stage, 1.0, if play { 1.0 } else { 0.5 });
        }
        if trigger == "slam" && claw && cue.car() >= 0 {
            self.boss_news[5] += 1.0;
            stage.set(CLAW, "catch", self.boss_news[5]);
        }
        let far = length(sub(cue.at, self.ear));
        self.pressed = self.pressed.max(press * (1.0 - far / 60.0).max(0.0));
        self.bows = self.bows.max(press);
    }

    /// Gladeport's storm, as it is in every frame: the match can take back what it said.
    fn storm(&mut self, stage: &mut impl Stage, storm: &[f32]) {
        let get = |i: u32| storm[i as usize];
        let paused = self.events <= 0.0;
        let on = |x: f32| if paused { 0.0 } else { x };
        let (until, blows) = (get(game_sound_storm::UNTIL), get(game_sound_storm::BLOWS));
        let wind = if blows > 0.0 {
            1.0
        } else if until > 0.0 {
            lerp(0.5, 0.15, (until / STORM_WARNS).min(1.0))
        } else {
            0.0
        };
        // The rain that falls on the camera says whether there is a roof over it.
        let rain = get(game_sound_storm::RAIN);
        let under = (1.0 - rain / 0.3).clamp(0.0, 1.0);
        stage.set(PLACE, "wind", wind);
        stage.set(PLACE, "rain", (0.3 + 0.7 * wind).max(rain));
        stage.set(PLACE, "under", under);

        // It is all around you, and a little more where it comes from.
        let way = get(game_sound_storm::WAY);
        let right = [-self.ahead[2], 0.0, self.ahead[0]];
        let side = -dot([way.sin(), 0.0, way.cos()], right);
        let at = add_scaled(add_scaled(self.ear, 10.0, self.ahead), 6.0 * side, right);
        stage.place(WIND, at);
        stage.set(WIND, "wind", on(wind));
        stage.set(WIND, "howls", on((blows / LIES_DOWN).min(1.0)));
        stage.set(WIND, "carries", on(f32::from(self.flies)));
        stage.set(WIND, "air", 0.05 + 0.45 * under);
        let shelter = 1.0 - 0.5 * under;
        stage.set(WIND, "gain", level::STORM * shelter * self.world);

        let strikes = get(game_sound_storm::STRIKES);
        let car = get(game_sound_storm::ON);
        if strikes <= 0.0 || paused {
            self.charged = None;
            stage.set(BOLT, "charge", 0.0);
            // The thunder of the last one still rolls.
            let (gain, air, _) = self.hear(self.struck, [0.0; 3], &REACH_BOLT);
            stage.set(BOLT, "air", 0.6 * air);
            stage.set(BOLT, "gain", gain * level::BOLT * self.events);
            return;
        }
        let mine = self.screen == game_screen::PLAY && car as usize == self.me + 1;
        let at = v3(&storm[game_sound_storm::AT as usize..]);
        let (gain, air, _) = self.hear(at, [0.0; 3], &REACH_CHARGE);
        // On me it is all around me.
        let (gain, air, at) = if mine {
            (
                level::MY_CHARGE,
                0.0,
                add_scaled(self.ear, BEHIND, self.ahead),
            )
        } else {
            (gain * level::CHARGE, air, at)
        };
        stage.place(BOLT, at);
        stage.set(BOLT, "mine", f32::from(mine));
        stage.set(BOLT, "charge", (1.0 - strikes / CRACKLES).clamp(0.01, 1.0));
        stage.set(BOLT, "air", air);
        stage.set(BOLT, "gain", gain * self.events);
        if self.charged.is_some_and(|was| was != car) {
            self.storm_news[0] += 1.0;
            stage.set(BOLT, "hop", self.storm_news[0]);
        }
        self.charged = Some(car);
        if mine {
            self.pressed = self.pressed.max(WARNING);
            self.bows = self.bows.max(0.6);
        }
    }

    fn strike(&mut self, stage: &mut impl Stage, cue: &Cue) {
        self.struck = cue.at;
        self.charged = None;
        let (gain, air, _) = self.hear(cue.at, [0.0; 3], &REACH_BOLT);
        let far = length(sub(cue.at, self.ear));
        self.storm_news[1] += 1.0;
        stage.place(BOLT, cue.at);
        stage.set(BOLT, "charge", 0.0);
        stage.set(BOLT, "mast", f32::from(cue.car() < 0));
        stage.set(BOLT, "after", (far / SOUND).min(1.0));
        stage.set(BOLT, "air", 0.6 * air);
        stage.set(BOLT, "gain", gain * level::BOLT * self.events);
        stage.set(BOLT, "strike", self.storm_news[1]);
        let press = 0.7 * (1.0 - far / 90.0).max(0.0);
        self.pressed = self.pressed.max(press);
        self.bows = self.bows.max(press);
    }

    fn ambience(&mut self, stage: &mut impl Stage) {
        let voice = PLACE;
        let turn = self.ahead[0].atan2(-self.ahead[2]) / core::f32::consts::TAU;
        // Higher up it is further away.
        let sea = (0.85 - 0.05 * self.ear[1].max(0.0)).clamp(0.3, 1.0);
        let where_ = match self.arena {
            arena::NEON_MILE => 1.0,
            arena::DRYDOCK => 2.0,
            arena::GLADEPORT => 3.0,
            _ => 0.0,
        };
        stage.set(voice, "where", where_);
        stage.set(voice, "turn", turn);
        stage.set(voice, "sea", sea);
        stage.set(voice, "gain", level::PLACE * self.events);
        stage.set(voice, "soft", if self.paused { 0.0 } else { self.softly });
    }

    /// The band knows which screen this is and how long the match still lasts.
    fn music(&mut self, stage: &mut impl Stage, hud: &[f32]) {
        let get = |i: u32| hud[i as usize];
        // In a pause it stands still, and goes on from there. While the others are waited for
        // it plays on, low, and doesn't follow the clock, which stands.
        let plays = self.screen != game_screen::PAUSED;
        stage.set(MUSIC, "play", if plays { 1.0 } else { 0.0 });
        if !plays {
            return;
        }
        let clock = get(game_hud::CLOCK);
        let (scene, left, level) = match self.screen {
            game_screen::PLAY => match get(game_hud::PHASE) as u32 {
                sim_phase::COUNTDOWN => (Scene::Wait, clock, level::MUSIC),
                sim_phase::PLAY if clock > LAST_MINUTE => {
                    (Scene::Match, clock - LAST_MINUTE, level::MUSIC)
                }
                sim_phase::PLAY => (Scene::Last, clock, level::MUSIC),
                sim_phase::OVER => (Scene::Over, -1.0, level::MUSIC),
                _ => (Scene::Match, -1.0, level::MUSIC),
            },
            game_screen::RESULTS => (Scene::Over, -1.0, level::MUSIC),
            _ => (Scene::Title, -1.0, level::MUSIC_TITLE),
        };
        stage.set(MUSIC, "scene", scene as u32 as f32);
        stage.set(MUSIC, "seed", self.tune);
        let left = if self.stands.is_some() { -1.0 } else { left };
        let level = level * (1.0 - (1.0 - level::MUSIC_WAITS) * self.waits);
        stage.set(MUSIC, "clock", left);
        stage.set(MUSIC, "duck", self.bows.max(self.pressed).min(1.0));
        stage.set(MUSIC, "gain", level);
    }

    /// What the numbers say that no event does.
    fn warn(&mut self, stage: &mut impl Stage, hud: &[f32]) {
        let get = |i: u32| hud[i as usize];
        let phase = get(game_hud::PHASE) as u32;
        let clock = get(game_hud::CLOCK).ceil() as i32;
        let counting = phase == sim_phase::COUNTDOWN || (phase == sim_phase::PLAY && clock <= 10);
        if counting && clock != self.count && clock > 0 {
            let kind = if phase == sim_phase::COUNTDOWN {
                Say::Count
            } else {
                Say::Tick
            };
            self.say(stage, kind, 1.0);
        }
        self.count = if counting { clock } else { 0 };
        if phase == sim_phase::OVER {
            return;
        }

        let heat = get(game_hud::HEAT);
        if heat > 0.8 && !self.hot && get(game_hud::JAMMED) < 0.5 {
            self.say(stage, Say::Hot, 1.0);
            self.hot = true;
        } else if heat < 0.55 {
            self.hot = false;
        }

        let health = get(game_hud::HEALTH);
        let low = if get(game_hud::WRECKED) > 0.0 || health > 0.35 {
            0
        } else if health > 0.15 {
            1
        } else {
            2
        };
        // The hit that did it is louder than any word: only when it has rung out.
        if low == 0 {
            self.low_at = None;
        } else if low > self.low {
            self.low_at = Some(self.now + AFTER_A_HIT);
        }
        if self.low_at.is_some_and(|at| self.now >= at) {
            self.low_at = None;
            self.say(stage, Say::Low, 1.0 - health);
            self.pressed = self.pressed.max(WARNING);
        }
        self.low = low;

        let threat = get(game_hud::THREAT) > 0.5;
        if threat && !self.threat && self.now - self.threat_at > 1.5 {
            self.threat_at = self.now;
            self.say(stage, Say::Threat, 1.0);
            self.pressed = self.pressed.max(WARNING);
        }
        self.threat = threat;

        let leads = get(game_hud::LEADER) as i32;
        if phase == sim_phase::PLAY && leads != self.leads && leads >= 0 {
            let me = self.me as i32;
            let mattered = (leads == me || self.leads == me) && self.now - self.lead_at > 3.0;
            if mattered {
                self.lead_at = self.now;
                self.say(stage, Say::Lead, if leads == me { 1.0 } else { 0.0 });
            }
            self.leads = leads;
        }
    }

    // ── Events ──────────────────────────────────────────────────────────────

    pub fn cue(&mut self, stage: &mut impl Stage, cue: &Cue) {
        // Something happens again, and it can be here before the numbers that say so.
        if self.paused && self.stands.is_some() && self.screen == game_screen::PLAY {
            self.stands = None;
            self.paused = false;
            self.events = 1.0;
        }
        if self.events == 0.0 {
            return;
        }
        let car = cue.car();
        let mine = car == self.watched as i32;
        let my_own = self.screen == game_screen::PLAY && car == self.me as i32;
        match cue.kind {
            sim_event::HIT => {
                let Ok(car) = usize::try_from(car) else {
                    return;
                };
                if car >= CARS || !fresh(&mut self.hits[car], self.now, cue.value) {
                    return;
                }
                let kind = if cue.made_of() < 0 {
                    Blow::Concrete as u32
                } else {
                    cue.made_of() as u32
                };
                self.blow(stage, kind, cue.value, cue.at, level::IMPACT);
                if mine {
                    self.bows = self.bows.max(dsp::ramp(cue.value, 6.0, 16.0));
                }
            }
            sim_event::PROP => {
                let kind = cue.made_of().max(0) as u32;
                if fresh(&mut self.prop_hit, self.now, cue.value) {
                    self.blow(stage, kind, cue.value, cue.at, 0.8 * level::IMPACT);
                }
            }
            game_cue::BOUNCE => {
                let kind = cue.made_of().max(0) as u32;
                let piece = kind.checked_sub(game_sound_of::PANEL);
                let Some(last) = piece.and_then(|i| self.piece_hits.get_mut(i as usize)) else {
                    return;
                };
                if fresh(last, self.now, cue.value) {
                    // Tin makes far more noise for its weight than a car.
                    let speed = 1.6 * cue.value;
                    self.blow(stage, kind, speed, cue.at, 1.4 * level::IMPACT);
                }
            }
            sim_event::HOP | sim_event::LAND => {
                let Ok(index) = usize::try_from(car) else {
                    return;
                };
                if index >= CARS {
                    return;
                }
                let voice = Voice {
                    family: Family::Road,
                    index,
                };
                if cue.kind == sim_event::LAND {
                    self.lands[index] += 1.0;
                    stage.set(voice, "land_speed", cue.value);
                    stage.set(voice, "land", self.lands[index]);
                } else {
                    self.hops[index] += 1.0;
                    stage.set(voice, "hop", self.hops[index]);
                }
            }
            sim_event::SHOT => self.shot(stage, cue, mine),
            sim_event::JAM => self.fire(stage, Fire::Jam, 1.0, cue.at, mine, &REACH_IMPACT),
            sim_event::LAUNCH => {
                if let Some(kind) = launch_of(cue.other()) {
                    self.fire(stage, kind, 1.0, cue.at, mine, &REACH_WEAPON);
                }
            }
            sim_event::BOUNCE => {
                self.fire(stage, Fire::Bounce, cue.value, cue.at, false, &REACH_WEAPON)
            }
            sim_event::EXPLODE => {
                let stars = [sim_how::SKYROCKET, sim_how::ROOF].map(|how| how as i32);
                let kind = if stars.contains(&cue.other()) {
                    Fire::Stars
                } else {
                    Fire::Explosion
                };
                self.fire(stage, kind, cue.value, cue.at, false, &REACH_BLAST);
                let far = length(sub(cue.at, self.ear));
                let press = 0.6 * (cue.value / 6.0).min(1.0) * (1.0 - far / 35.0).max(0.0);
                self.pressed = self.pressed.max(press);
                self.bows = self.bows.max(press);
            }
            sim_event::SAVED => self.fire(stage, Fire::Saved, 1.0, cue.at, mine, &REACH_IMPACT),
            sim_event::PARRY => {
                let kind = if cue.value > 0.5 {
                    Fire::Parry
                } else {
                    Fire::Flash
                };
                self.fire(stage, kind, 1.0, cue.at, mine, &REACH_WEAPON);
            }
            sim_event::ZAP => self.zap(stage, cue, mine),
            sim_event::STICK => {
                let held = cue.other() == self.watched as i32;
                let on = if cue.other() >= 0 { 1.0 } else { 0.0 };
                let kind = if cue.value as u32 == sim_weapon::GUM {
                    Fire::Splat
                } else {
                    Fire::Clamp
                };
                self.fire(stage, kind, on, cue.at, held, &REACH_WEAPON);
            }
            sim_event::SNAP => self.fire(stage, Fire::Snap, 1.0, cue.at, mine, &REACH_WEAPON),
            sim_event::SPECIAL => {
                let ball = cue.other() == car_special::BALL as i32;
                let kind = match u32::try_from(cue.other()) {
                    Ok(car_special::HARPOON) => Fire::Harpoon,
                    Ok(car_special::PIPS) => Fire::Pips,
                    Ok(car_special::BALL) => Fire::Chain,
                    Ok(car_special::AFTERBURN) => Fire::Ignite,
                    Ok(car_special::SUNROOF) => Fire::Roof,
                    Ok(car_special::COMPACTOR) => Fire::Jaws,
                    // The water has a voice of its own.
                    Ok(car_special::WIPEOUT | car_special::UNDERTOW) => {
                        if let Some(at) = usize::try_from(car)
                            .ok()
                            .and_then(|i| self.water_at.get_mut(i))
                        {
                            *at = Some(cue.at);
                        }
                        return;
                    }
                    _ => return,
                };
                if let Some(chain) = usize::try_from(car)
                    .ok()
                    .and_then(|i| self.chain.get_mut(i))
                {
                    *chain = if ball { 1.0 } else { 0.0 };
                }
                self.fire(stage, kind, 1.0, cue.at, mine, &REACH_WEAPON);
            }
            sim_event::HOOK => {
                let holds = cue.other() >= 0;
                if holds {
                    if let Some(chain) = usize::try_from(car)
                        .ok()
                        .and_then(|i| self.chain.get_mut(i))
                    {
                        *chain = 0.0;
                    }
                }
                // Both ends of the rope pull.
                let near = holds && (mine || cue.other() == self.watched as i32);
                let power = if holds { 1.0 } else { 0.0 };
                self.fire(stage, Fire::Bite, power, cue.at, near, &REACH_WEAPON);
            }
            sim_event::LOOSE => {
                let chain = usize::try_from(car).ok().and_then(|i| self.chain.get(i));
                let chain = chain.copied().unwrap_or(0.0);
                self.fire(stage, Fire::Part, chain, cue.at, mine, &REACH_WEAPON);
            }
            sim_event::BALL => {
                let Some(last) = usize::try_from(car)
                    .ok()
                    .and_then(|i| self.balls.get_mut(i))
                else {
                    return;
                };
                // It rolls and drags behind the car: only a blow is a clang.
                if cue.value < 2.0 || !fresh(last, self.now, cue.value) {
                    return;
                }
                let held = cue.other() == self.watched as i32;
                let power = cue.value / 25.0;
                self.fire(stage, Fire::Clang, power, cue.at, held, &REACH_BLAST);
            }
            sim_event::WHEEL => self.wheel(stage, cue),
            sim_event::CRANE => self.mark = Some(cue.at),
            sim_event::GRAB => self.grab(stage, cue),
            sim_event::BOSS => self.boss_says(stage, cue),
            // It isn't solid for a car, so there is no HIT.
            sim_event::HURT if self.charges && cue.value >= RAMS => {
                self.blow(stage, Blow::Car as u32, 20.0, cue.at, level::IMPACT);
            }
            sim_event::THROWN => {
                self.fire(stage, Fire::Thrown, cue.value, cue.at, mine, &REACH_WEAPON)
            }
            sim_event::BURST => {
                self.fire(stage, Fire::Burst, 1.0, cue.at, false, &REACH_BLAST);
                let far = length(sub(cue.at, self.ear));
                let press = 0.5 * (1.0 - far / 35.0).max(0.0);
                self.pressed = self.pressed.max(press);
                self.bows = self.bows.max(press);
            }
            sim_event::SWALLOW | sim_event::CHEW | sim_event::SPIT => {
                let kind = match cue.kind {
                    sim_event::SWALLOW => Fire::Swallow,
                    sim_event::CHEW if cue.other() < 0 => Fire::Shut,
                    sim_event::CHEW => Fire::Chew,
                    _ => Fire::Spit,
                };
                // The one who chews hears it as near as the one between its teeth.
                let near = mine || cue.other() == self.watched as i32;
                self.fire(stage, kind, 1.0, cue.at, near, &REACH_WEAPON);
            }
            sim_event::CLOSE => self.missed(stage, cue),
            // Not sim_event::CHARGE: whom it is on now is in `storm`.
            sim_event::BOLT => self.strike(stage, cue),
            sim_event::REELS if self.screen == game_screen::PLAY => {
                self.say(stage, Say::Reels, cue.value);
            }
            sim_event::JACKPOT if self.screen == game_screen::PLAY => {
                let kind = match u32::try_from(cue.other()) {
                    Ok(sim_jackpot::MOON) => Say::Moon,
                    Ok(sim_jackpot::SWAP) => Say::Swap,
                    Ok(sim_jackpot::TURBO) => Say::Turbo,
                    Ok(sim_jackpot::ARSENAL) => Say::Arsenal,
                    Ok(sim_jackpot::TILT) => Say::Tilt,
                    _ => return,
                };
                self.say(stage, kind, 1.0);
            }
            sim_event::PICKUP => self.fire(stage, Fire::Pickup, 1.0, cue.at, mine, &REACH_IMPACT),
            sim_event::POINTS if my_own => {
                let times = cue.other();
                if times > 0 {
                    self.say(stage, Say::Wrecked, times as f32);
                } else {
                    self.say(stage, Say::Points, cue.value);
                }
            }
            sim_event::PHASE
                if self.screen == game_screen::PLAY && cue.value as u32 == sim_phase::PLAY =>
            {
                self.say(stage, Say::Go, 1.0);
            }
            sim_event::PHASE
                if self.screen == game_screen::PLAY && cue.value as u32 == sim_phase::OVER =>
            {
                self.crowd(stage, 1.0, 1.0);
            }
            // Its bang is an EXPLODE, its splash is in `car`. Here is what people think of it.
            sim_event::WRECK => {
                if self.arena == arena::GLADEPORT && cue.value as u32 == sim_how::FALL {
                    // Something lives in the bog.
                    self.fire(stage, Fire::Maw, MAW_SNAPS, cue.at, mine, &REACH_WEAPON);
                }
                let by = cue.other();
                if by < 0 || by == car {
                    self.crowd(stage, 0.0, 0.7);
                } else if by == self.me as i32 && self.screen == game_screen::PLAY {
                    // Their praise is for you, not for the one who wrecked you and whom you watch.
                    self.crowd(stage, 1.0, 0.85);
                } else {
                    self.crowd(stage, 1.0, 0.5);
                }
            }
            _ => {}
        }
    }

    /// The voices have played what they were told.
    pub fn played(&mut self) {
        self.seen = None;
    }

    /// The people who watch. `joy`: 0 they sigh, 1 they cheer.
    fn crowd(&mut self, stage: &mut impl Stage, joy: f32, much: f32) {
        let new = (joy, much);
        let (joy, much) = self.seen.filter(|seen| *seen > new).unwrap_or(new);
        self.seen = Some((joy, much));
        self.cheers += 1.0;
        stage.set(PLACE, "joy", joy);
        stage.set(PLACE, "much", much);
        // It can be what ends a pause, before the next frame says so.
        stage.set(PLACE, "gain", level::PLACE * self.events);
        stage.set(PLACE, "trigger", self.cheers);
    }

    fn shot(&mut self, stage: &mut impl Stage, cue: &Cue, mine: bool) {
        let index = cue.car().clamp(0, CARS as i32 - 1) as usize;
        let voice = Voice {
            family: Family::Weapon,
            index,
        };
        let (gain, air, _) = self.hear(cue.at, [0.0; 3], &REACH_GUN);
        let gain = if mine {
            level::MY_GUN
        } else {
            level::GUN * gain
        };
        let at = if mine {
            add_scaled(self.ear, BEHIND, self.ahead)
        } else {
            cue.at
        };
        let slot = &mut self.weapons[index];
        slot.count += 1.0;
        let count = slot.count;
        stage.place(voice, at);
        stage.set(voice, "kind", Fire::Shot as u32 as f32);
        stage.set(voice, "near", if mine { 1.0 } else { 0.0 });
        stage.set(voice, "air", if mine { 0.0 } else { air });
        stage.set(voice, "gain", gain * self.events);
        stage.set(voice, "trigger", count);

        // Where it goes in. Ten a second are plenty for one gun.
        if cue.made_of() >= 0 && self.now - self.bullet[index] > 0.07 {
            self.bullet[index] = self.now;
            let end = add_scaled(cue.at, cue.value, cue.normal());
            let kind = if cue.made_of() as u32 == game_sound_of::CAR {
                Blow::Bullet
            } else {
                Blow::Chip
            };
            self.blow(stage, kind as u32, 6.0, end, level::BULLET);
        }
    }

    /// Lightning goes from car to car within one moment. Each jump starts where the last one
    /// ended, and is heard where it passes you closest.
    fn zap(&mut self, stage: &mut impl Stage, cue: &Cue, mine: bool) {
        let (end, when, jumps) = self.bolt;
        let goes_on = when == self.now && length(sub(cue.at, end)) < 1.0;
        let jumps = if goes_on { jumps + 1 } else { 0 };
        let end = add_scaled(cue.at, cue.value, cue.normal());
        self.bolt = (end, self.now, jumps);
        let along = dot(sub(self.ear, cue.at), cue.normal()).clamp(0.0, cue.value.max(0.0));
        let at = add_scaled(cue.at, along, cue.normal());
        let mine = mine && jumps == 0;
        self.fire(stage, Fire::Zap, jumps as f32, at, mine, &REACH_WEAPON);
    }

    /// A car just missed another. Only what misses the car you watch is worth a sound: the air
    /// is heard on the side where it went by, and the faster the sharper. The gulp is for your
    /// own turbo, so not for the car that wrecked you while you watch it, nor on the title.
    fn missed(&mut self, stage: &mut impl Stage, cue: &Cue) {
        let other = usize::try_from(cue.other()).ok().filter(|i| *i < CARS);
        let Some(other) = other.filter(|_| cue.car() == self.watched as i32) else {
            return;
        };
        let (_, mine) = self.moves[self.watched];
        let (at, velocity) = self.moves[other];
        let to = sub(at, cue.at);
        // Between the two, but on its side. What the game says about it can come late.
        let far = length(to).max(0.1);
        let side = add_scaled(self.ear, cue.value.clamp(1.0, 4.0) / far, to);
        let fast = length(sub(velocity, mine)) / 50.0;
        let my_own = self.screen == game_screen::PLAY && self.watched == self.me;
        self.fire(stage, Fire::Close, fast, side, my_own, &REACH_WEAPON);
        if my_own {
            self.bows = self.bows.max(0.4);
        }
    }

    fn blow(&mut self, stage: &mut impl Stage, kind: u32, speed: f32, at: V3, level: f32) {
        let (gain, air, _) = self.hear(at, [0.0; 3], &REACH_IMPACT);
        let gain = gain * level * self.events;
        let bullet = kind >= Blow::Bullet as u32;
        // What a blow of that speed comes to (impact's own aims).
        let hard = if bullet {
            0.2
        } else {
            (speed / 16.0).min(1.0).powf(1.2)
        };
        let long = if bullet { 0.2 } else { 0.25 + 0.9 * hard };
        // A wreck throws off a dozen parts at once. They never hold a voice that a crash needs.
        let (weight, held) = if (game_sound_of::PANEL..=game_sound_of::TYRE).contains(&kind) {
            (0.3, 0.3)
        } else {
            (1.0, long)
        };
        let weight = gain * hard * weight;
        let Some(index) = choose(&mut self.impacts, 0, self.now, weight, held) else {
            return;
        };
        let voice = Voice {
            family: Family::Impact,
            index,
        };
        stage.place(voice, at);
        stage.set(voice, "kind", kind as f32);
        stage.set(voice, "speed", speed);
        stage.set(voice, "air", air);
        stage.set(voice, "gain", gain);
        stage.set(voice, "trigger", self.impacts[index].count);
    }

    fn fire(
        &mut self,
        stage: &mut impl Stage,
        kind: Fire,
        power: f32,
        at: V3,
        mine: bool,
        reach: &Reach,
    ) {
        let (gain, air, _) = self.hear(at, [0.0; 3], reach);
        // What is mine is right in front of me, but for a car that goes by.
        let (gain, air, at) = if mine && kind != Fire::Close {
            (0.8, 0.0, add_scaled(self.ear, BEHIND, self.ahead))
        } else {
            (gain, air, at)
        };
        let gain = gain * level::WEAPON * self.events;
        let (loud, long) = match kind {
            // From a roof fifteen of them burst in a second. The oldest makes way.
            Fire::Stars if power < 3.0 => (0.3, 0.3),
            Fire::Explosion | Fire::Stars => (1.0, 0.5 + 0.2 * power),
            Fire::Splash | Fire::Bog => (0.8, 1.6),
            Fire::Maw => (0.7, 1.0),
            Fire::Parry => (0.9, 1.0),
            Fire::Rocket | Fire::Seeker | Fire::Pinball | Fire::Volley => (0.7, 0.6),
            Fire::Zap => (0.7, 0.4),
            Fire::Splat if power > 0.5 => (0.6, 0.7),
            Fire::Snap => (0.6, 0.4),
            Fire::Harpoon | Fire::Ignite => (0.7, 0.6),
            Fire::Pips => (0.4, 0.7),
            Fire::Roof => (0.5, 1.4),
            Fire::Jaws | Fire::Chew | Fire::Shut => (0.6, 0.3),
            Fire::Swallow | Fire::Spit | Fire::Thrown => (0.7, 0.5),
            Fire::Burst => (1.0, 1.2),
            Fire::Chain => (0.6, 0.6),
            Fire::Bite if power > 0.5 => (0.7, 0.9),
            Fire::Part => (0.6, 0.4),
            Fire::Clang => (power.clamp(0.1, 1.0), 0.6),
            Fire::Bounce => (0.5, 0.4),
            Fire::Close => (0.6, 0.3),
            _ => (0.3, 0.3),
        };
        let Some(index) = choose(&mut self.weapons, GUNS, self.now, gain * loud, long) else {
            return;
        };
        let voice = Voice {
            family: Family::Weapon,
            index,
        };
        stage.place(voice, at);
        stage.set(voice, "kind", kind as u32 as f32);
        stage.set(voice, "power", power);
        stage.set(voice, "near", if mine { 1.0 } else { 0.0 });
        stage.set(voice, "air", air);
        stage.set(voice, "gain", gain);
        stage.set(voice, "trigger", self.weapons[index].count);
    }

    /// The interface speaks. The page uses it for its buttons too.
    pub fn say(&mut self, stage: &mut impl Stage, kind: Say, power: f32) {
        // One voice for what you do, one for what the game tells you, and one for the slot
        // machine: points must not stop its reels.
        let index = match kind {
            Say::Move | Say::Choose | Say::Back => 0,
            Say::Reels | Say::Moon | Say::Swap | Say::Turbo | Say::Arsenal | Say::Tilt => MACHINE,
            _ => 1,
        };
        let voice = Voice {
            family: Family::Interface,
            index,
        };
        self.words[index].count += 1.0;
        // The countdown and the last seconds are on the beat: they need no room.
        if index > 0 && !matches!(kind, Say::Count | Say::Tick) {
            self.bows = self.bows.max(0.8);
        }
        stage.set(voice, "kind", kind as u32 as f32);
        stage.set(voice, "power", power);
        stage.set(voice, "gain", level::INTERFACE);
        stage.set(voice, "trigger", self.words[index].count);
    }
}

/// Whether a blow is news: one car that grinds along a wall hits it many times a second.
fn fresh(last: &mut (f32, f32), now: f32, value: f32) -> bool {
    if now - last.0 < 0.14 && value < 1.6 * last.1 {
        return false;
    }
    *last = (now, value);
    true
}

/// A voice for a sound that is `loud` and lasts `long`: a free one, or the one with the
/// least left to say, if that is less than this.
fn choose(slots: &mut [Slot], from: usize, now: f32, loud: f32, long: f32) -> Option<usize> {
    if loud < 0.004 {
        return None;
    }
    let left = |s: &Slot| {
        if s.until <= now {
            0.0
        } else {
            s.loud * (s.until - now)
        }
    };
    let index = (from..slots.len()).min_by(|a, b| left(&slots[*a]).total_cmp(&left(&slots[*b])))?;
    if left(&slots[index]) > loud * long {
        return None;
    }
    slots[index] = Slot {
        count: slots[index].count + 1.0,
        until: now + long,
        loud,
    };
    Some(index)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::scene::{car_at, cue, hud, shot_at};
    use crate::voices::FAMILIES;
    use std::collections::HashMap;

    /// Remembers what it was told, and knows which parameters there are.
    #[derive(Default)]
    struct Heard {
        told: Vec<(usize, usize)>, // which voices, in order
        values: HashMap<(usize, usize, &'static str), f32>,
        places: HashMap<(usize, usize), V3>,
    }
    impl Stage for Heard {
        fn set(&mut self, voice: Voice, param: &'static str, value: f32) {
            let spec = &FAMILIES[voice.family as usize];
            assert!(voice.index < spec.voices, "{voice:?}");
            assert!(
                spec.params.iter().any(|p| p.name == param),
                "{} has no {param}",
                spec.name
            );
            assert!(value.is_finite(), "{voice:?} {param}");
            self.told.push((voice.family as usize, voice.index));
            self.values
                .insert((voice.family as usize, voice.index, param), value);
        }
        fn place(&mut self, voice: Voice, at: V3) {
            assert!(at.iter().all(|x| x.is_finite()));
            self.places.insert((voice.family as usize, voice.index), at);
        }
        fn listen(&mut self, _at: V3, _ahead: V3) {}
    }
    impl Heard {
        fn get(&self, family: Family, index: usize, param: &'static str) -> f32 {
            self.values
                .get(&(family as usize, index, param))
                .copied()
                .unwrap_or(0.0)
        }
        /// The voices of a family that play something.
        fn triggers(&self, family: Family) -> f32 {
            (0..FAMILIES[family as usize].voices)
                .map(|i| self.get(family, i, "trigger"))
                .sum()
        }
    }

    #[test]
    fn what_happens_right_after_a_pause_is_as_loud_as_ever() {
        // Whatever voice hears of it: also one that plays something lasting as well.
        let gains = |boss: u32, pause: bool, cue: &Cue| {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let charges = sim_boss_state::CHARGES;
            let [play, paused] = [game_screen::PLAY, game_screen::PAUSED].map(|screen| {
                let mut hud = with_boss(screen, boss, charges, 0.0);
                // Where the crane is, and the storm.
                let at = (game_hud::SOUND + game_sound::ARENA) as usize;
                hud[at] = match boss {
                    0 => arena::DRYDOCK as f32,
                    sim_boss::CLAW => arena::GLADEPORT as f32,
                    _ => hud[at],
                };
                hud
            });
            d.frame(&mut s, &play, 1.0);
            d.frame(&mut s, &play, 2.0);
            if pause {
                d.frame(&mut s, &paused, 2.1);
            }
            d.frame(&mut s, &play, 3.0);
            s.told.clear();
            d.cue(&mut s, cue);
            let told = std::mem::take(&mut s.told);
            told.into_iter()
                .map(|(family, i)| ((family, i), s.values[&(family, i, "gain")]))
                .collect::<HashMap<_, _>>()
        };
        let mut families = std::collections::BTreeSet::new();
        for boss in [0, sim_boss::CLAW, sim_boss::RUNAWAY] {
            for (kind, other) in (0..64).flat_map(|kind| (-1..12).map(move |other| (kind, other))) {
                let mut cue = cue(kind, 0, 45.0, [3.0, 0.0, 4.0]);
                cue.more[game_cue::OTHER as usize] = other as f32;
                let [on, paused] = [false, true].map(|pause| gains(boss, pause, &cue));
                assert_eq!(on, paused, "{boss} {kind} {other}");
                families.extend(on.keys().map(|(family, _)| *family));
            }
        }
        for family in [
            Family::Road,
            Family::Impact,
            Family::Weapon,
            Family::Place, // the people in it
            Family::Interface,
            Family::Wheel,
            Family::Claw,
            Family::Runaway,
            Family::Crane,
            Family::Storm,
        ] {
            assert!(families.contains(&(family as usize)), "{family:?}");
        }
    }

    #[test]
    fn my_engine_is_in_front_and_the_others_are_where_they_are() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        let gain = |i| s.get(Family::Engine, i, "gain");
        assert!(gain(0) > gain(1) && gain(1) > gain(3) && gain(3) > 0.0);
        assert_eq!(s.places[&(0, 1)], [20.0, 0.0, 0.0]);
        assert!(s.places[&(0, 0)][0].abs() < 0.01);
    }

    #[test]
    fn every_car_has_an_engine_a_body_and_a_horn_of_its_own() {
        let kinds = crate::layout::car::KINDS as usize;
        assert_eq!(engine::CARS, kinds, "a row in SPECS");
        assert_eq!(road::CARS, kinds, "a row in BODIES");
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        for i in 0..CARS {
            h[car_at(i, game_sound_car::KIND)] = (3 - i) as f32;
        }
        h[car_at(2, game_sound_car::HORN)] = 1.0;
        d.frame(&mut s, &h, 1.0);
        for i in 0..CARS {
            assert_eq!(s.get(Family::Engine, i, "car"), (3 - i) as f32);
            assert_eq!(s.get(Family::Road, i, "car"), (3 - i) as f32);
            let horn = if i == 2 { 1.0 } else { 0.0 };
            assert_eq!(s.get(Family::Engine, i, "horn"), horn);
        }
    }

    #[test]
    fn what_comes_at_you_is_higher() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        let c = (game_hud::SOUND
            + game_sound::CARS
            + 3 * game_sound_car::SIZE
            + game_sound_car::VELOCITY) as usize;
        h[c + 2] = -30.0;
        d.frame(&mut s, &h, 1.0);
        assert!(s.get(Family::Engine, 3, "doppler") > 1.05);
        h[c + 2] = 30.0;
        d.frame(&mut s, &h, 1.1);
        assert!(s.get(Family::Engine, 3, "doppler") < 0.95);
    }

    #[test]
    fn the_music_knows_where_it_is() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::TITLE);
        let get = |s: &Heard, param| s.get(Family::Music, 0, param);
        d.frame(&mut s, &h, 1.0);
        assert_eq!(get(&s, "scene"), Scene::Title as u32 as f32);
        let title = get(&s, "gain");
        h[game_hud::SCREEN as usize] = game_screen::PLAY as f32;
        for (phase, clock, scene, left) in [
            (sim_phase::COUNTDOWN, 3.0, Scene::Wait, 3.0),
            (sim_phase::PLAY, 299.0, Scene::Match, 239.0),
            (sim_phase::PLAY, 60.0, Scene::Last, 60.0),
            (sim_phase::PLAY, 5.0, Scene::Last, 5.0),
            (sim_phase::OVER, 0.0, Scene::Over, -1.0),
            (sim_phase::FREE, 0.0, Scene::Match, -1.0),
        ] {
            h[game_hud::PHASE as usize] = phase as f32;
            h[game_hud::CLOCK as usize] = clock;
            d.frame(&mut s, &h, 2.0);
            assert_eq!(get(&s, "scene"), scene as u32 as f32, "{phase} {clock}");
            assert_eq!(get(&s, "clock"), left, "{phase} {clock}");
        }
        assert!(get(&s, "gain") < title);

        // It stands still in a pause, and goes on with the same tune.
        let tune = get(&s, "seed");
        h[game_hud::SCREEN as usize] = game_screen::PAUSED as f32;
        d.frame(&mut s, &h, 3.0);
        assert_eq!(get(&s, "play"), 0.0);
        h[game_hud::SCREEN as usize] = game_screen::PLAY as f32;
        d.frame(&mut s, &h, 9.0);
        assert_eq!((get(&s, "play"), get(&s, "seed")), (1.0, tune));
        // Another match, another tune, also if it is the first one on this page again. But the
        // title goes on, however many cars one looks at.
        for screen in [game_screen::TITLE, game_screen::GARAGE] {
            for _ in 0..3 {
                h[game_hud::SCREEN as usize] = screen as f32;
                h[game_hud::MATCH as usize] += 1.0;
                d.frame(&mut s, &h, 9.5);
                assert_eq!(get(&s, "seed"), tune, "{screen}");
                assert_eq!(get(&s, "scene"), Scene::Title as u32 as f32);
            }
        }
        h[game_hud::SCREEN as usize] = game_screen::PLAY as f32;
        h[game_hud::MATCH as usize] += 1.0;
        d.frame(&mut s, &h, 10.0);
        assert_ne!(get(&s, "seed"), tune);
        d.leave(&mut s);
        assert_eq!(get(&s, "gain"), 0.0);
    }

    #[test]
    fn the_music_steps_back_for_a_blast_a_crash_and_a_warning() {
        let quiet = |happens: &dyn Fn(&mut Director, &mut Heard, &mut Vec<f32>)| {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let mut h = hud(game_screen::PLAY);
            h[game_hud::PHASE as usize] = sim_phase::PLAY as f32;
            h[game_hud::CLOCK as usize] = 100.0;
            d.frame(&mut s, &h, 5.0);
            assert_eq!(s.get(Family::Music, 0, "duck"), 0.0);
            happens(&mut d, &mut s, &mut h);
            d.frame(&mut s, &h, 5.016);
            d.frame(&mut s, &h, 5.032);
            let duck = s.get(Family::Music, 0, "duck");
            for i in 1..60 {
                d.frame(&mut s, &h, 5.0 + 0.1 * i as f32);
            }
            assert!(s.get(Family::Music, 0, "duck") < 0.01, "it comes back");
            duck
        };
        let blast = quiet(&|d, s, _| {
            d.cue(s, &cue(sim_event::EXPLODE, 1, 6.0, [3.0, 0.0, 0.0]));
        });
        let crash = quiet(&|d, s, _| d.cue(s, &cue(sim_event::HIT, 0, 15.0, [1.0, 0.0, 0.0])));
        let warning = quiet(&|_, _, h| h[game_hud::THREAT as usize] = 1.0);
        let touch = quiet(&|d, s, _| d.cue(s, &cue(sim_event::HIT, 0, 2.0, [1.0, 0.0, 0.0])));
        println!("{blast} {crash} {warning} {touch}");
        assert!(blast > 0.4 && crash > 0.5 && warning > 0.5 && touch == 0.0);
    }

    #[test]
    fn far_away_the_tyres_are_gone_but_not_the_landings() {
        let at = |metres: f32| {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let mut h = hud(game_screen::PLAY);
            h[car_at(1, game_sound_car::AT)] = metres;
            d.frame(&mut s, &h, 1.0);
            let gain = |family| s.get(family, 1, "gain");
            let tyres = s.get(Family::Road, 1, "tyres");
            (tyres, gain(Family::Road), gain(Family::Engine))
        };
        let [near, far, gone] = [40.0, 52.0, 65.0].map(at);
        assert!(near.0 == 1.0 && (0.2..0.8).contains(&far.0), "{far:?}");
        assert_eq!(gone.0, 0.0);
        assert!(gone.1 > 0.03 && gone.2 > 0.03, "{gone:?}");
    }

    #[test]
    fn a_pause_is_silent_but_for_its_menu() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        d.cue(&mut s, &cue(sim_event::HIT, 1, 15.0, [3.0, 0.0, 0.0]));
        d.frame(&mut s, &hud(game_screen::PAUSED), 1.1);
        assert_eq!(s.get(Family::Impact, 0, "gain"), 0.0);
        for family in [Family::Engine, Family::Road] {
            for i in 0..4 {
                assert_eq!(s.get(family, i, "gain"), 0.0);
            }
        }
        assert_eq!(s.get(Family::Place, 0, "gain"), 0.0);
        d.cue(&mut s, &cue(sim_event::EXPLODE, 1, 5.0, [3.0, 0.0, 0.0]));
        assert_eq!(s.triggers(Family::Weapon), 0.0);
        d.say(&mut s, Say::Move, 1.0);
        assert_eq!(s.triggers(Family::Interface), 1.0);
    }

    /// A match with others, which stands or not.
    fn with_others(stands: bool) -> Vec<f32> {
        let mut h = hud(game_screen::PLAY);
        h[game_hud::PHASE as usize] = sim_phase::PLAY as f32;
        h[game_hud::CLOCK as usize] = 200.0;
        h[(game_hud::SOUND + game_sound::WAITS) as usize] = f32::from(stands);
        h
    }

    #[test]
    fn while_the_others_are_waited_for_only_the_music_goes_on() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let engine = |s: &Heard| s.get(Family::Engine, 1, "gain");
        let music = |s: &Heard, param| s.get(Family::Music, 0, param);
        d.frame(&mut s, &with_others(false), 1.0);
        let (loud, band) = (engine(&s), music(&s, "gain"));
        assert!(loud > 0.0 && music(&s, "clock") > 0.0);
        let mut now = 1.0;
        let mut goes_on = |d: &mut Director, s: &mut Heard, stands: bool, seconds: f32| {
            for _ in 0..(seconds * 60.0).round() as u32 {
                now += 1.0 / 60.0;
                d.frame(s, &with_others(stands), now);
            }
        };
        // A line that stutters isn't heard.
        for _ in 0..5 {
            goes_on(&mut d, &mut s, true, 0.4);
            assert_eq!(engine(&s), loud);
            goes_on(&mut d, &mut s, false, 0.05);
        }
        d.cue(&mut s, &cue(sim_event::HIT, 1, 15.0, [3.0, 0.0, 0.0]));
        goes_on(&mut d, &mut s, true, 0.9);
        for family in [Family::Engine, Family::Road, Family::Impact, Family::Place] {
            assert_eq!(s.get(family, 0, "gain"), 0.0);
        }
        assert_eq!((music(&s, "play"), music(&s, "clock")), (1.0, -1.0));
        assert!((0.4..0.6).contains(&(music(&s, "gain") / band)));
        // The world comes back softly, the music with it.
        goes_on(&mut d, &mut s, false, 0.1);
        assert!((0.2..0.6).contains(&(engine(&s) / loud)), "{}", engine(&s));
        goes_on(&mut d, &mut s, false, 0.3);
        assert_eq!((engine(&s), music(&s, "gain")), (loud, band));
        assert!(music(&s, "clock") > 0.0);
    }

    #[test]
    fn what_ends_the_wait_for_the_others_is_heard() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        for now in [1.0, 1.4, 2.0] {
            d.frame(&mut s, &with_others(true), now);
        }
        assert_eq!(s.get(Family::Engine, 1, "gain"), 0.0);
        // It is here before the numbers.
        d.cue(&mut s, &cue(sim_event::EXPLODE, 1, 5.0, [3.0, 0.0, 0.0]));
        assert_eq!(s.triggers(Family::Weapon), 1.0);
        let loud = s.get(Family::Weapon, GUNS, "gain");
        d.frame(&mut s, &with_others(false), 2.02);
        assert_eq!(s.get(Family::Weapon, GUNS, "gain"), loud);
    }

    /// A boss in this state, 20 m ahead of me, and so many seconds until it strikes.
    fn with_boss(screen: u32, boss: u32, state: u32, left: f32) -> Vec<f32> {
        let mut h = hud(screen);
        h[game_hud::BOSS as usize] = boss as f32;
        h[game_hud::BOSS_HERE as usize] = 1.0;
        let at = (game_hud::SOUND + game_sound::BOSS) as usize;
        h[at + game_sound_boss::STATE as usize] = state as f32;
        h[at + game_sound_boss::AT as usize + 2] = 20.0;
        h[at + game_sound_boss::VELOCITY as usize + 2] = -12.0;
        h[at + game_sound_boss::LEFT as usize] = left;
        h
    }

    #[test]
    fn a_boss_is_heard_in_its_own_voice_and_says_when_it_strikes() {
        let play = game_screen::PLAY;
        let aims = sim_boss_state::AIMS;
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &with_boss(play, sim_boss::CLAW, 0, 0.0), 1.0);
        assert_eq!(s.get(Family::Claw, 0, "runs"), 12.0);
        assert_eq!(s.get(Family::Claw, 0, "warn"), 0.0);
        let mut before = 0.0;
        for left in [0.9, 0.5, 0.1] {
            d.frame(&mut s, &with_boss(play, sim_boss::CLAW, aims, left), 1.1);
            let warns = s.get(Family::Claw, 0, "warn");
            assert!(warns > before, "{warns} {before}");
            before = warns;
        }
        assert!(s.get(Family::Claw, 0, "gain") > 0.0);
        assert_eq!(s.get(Family::Runaway, 0, "gain"), 0.0);

        let (mut d, mut s) = (Director::default(), Heard::default());
        let told = |s: &Heard| {
            ["rolls", "looks", "locks", "charges"].map(|p| s.get(Family::Runaway, 0, p))
        };
        let runaway = |state, left| with_boss(play, sim_boss::RUNAWAY, state, left);
        d.frame(&mut s, &runaway(0, 0.0), 1.0);
        assert_eq!(told(&s), [12.0, 0.0, 0.0, 0.0]);
        let engine = s.get(Family::Engine, 1, "gain");
        d.frame(&mut s, &runaway(aims, 0.0), 1.1);
        assert_eq!(told(&s), [12.0, 1.0, 0.0, 0.0]);
        d.frame(&mut s, &runaway(aims, 0.6), 1.2);
        d.frame(&mut s, &runaway(aims, 0.6), 1.22);
        assert_eq!(told(&s), [12.0, 0.0, 1.0, 0.0]);
        // Everything else steps back.
        assert!(s.get(Family::Engine, 1, "gain") < 0.5 * engine);
        assert!(s.get(Family::Music, 0, "duck") > 0.9);
        // Being rammed is a blow, though no HIT says so.
        let hurt = cue(sim_event::HURT, 0, 45.0, [0.0, 0.0, 2.0]);
        d.cue(&mut s, &hurt);
        assert_eq!(s.triggers(Family::Impact), 0.0);
        d.frame(&mut s, &runaway(sim_boss_state::CHARGES, 0.0), 1.9);
        assert_eq!(told(&s), [12.0, 0.0, 0.0, 1.0]);
        d.cue(&mut s, &hurt);
        assert_eq!(s.triggers(Family::Impact), 1.0);
        assert_eq!(s.get(Family::Claw, 0, "gain"), 0.0);
        // A pause ends what it does.
        let paused = with_boss(game_screen::PAUSED, sim_boss::RUNAWAY, aims, 0.3);
        d.frame(&mut s, &paused, 2.0);
        assert_eq!(told(&s), [0.0; 4]);
        assert_eq!(s.get(Family::Runaway, 0, "gain"), 0.0);
    }

    #[test]
    fn each_news_of_a_boss_is_heard_once() {
        for (boss, family, news, trigger) in [
            (sim_boss::CLAW, Family::Claw, sim_boss_news::SLAMS, "slam"),
            (sim_boss::CLAW, Family::Claw, sim_boss_news::DROPS, "drop"),
            (sim_boss::CLAW, Family::Claw, sim_boss_news::HURT, "press"),
            (sim_boss::CLAW, Family::Claw, sim_boss_news::FALLS, "tilt"),
            (
                sim_boss::RUNAWAY,
                Family::Runaway,
                sim_boss_news::SLAMS,
                "slam",
            ),
            (
                sim_boss::RUNAWAY,
                Family::Runaway,
                sim_boss_news::HURT,
                "hurt",
            ),
            (
                sim_boss::RUNAWAY,
                Family::Runaway,
                sim_boss_news::FALLS,
                "falls",
            ),
        ] {
            let (mut d, mut s) = (Director::default(), Heard::default());
            d.frame(&mut s, &with_boss(game_screen::PLAY, boss, 0, 0.0), 1.0);
            let mut says = cue(sim_event::BOSS, -1, 1.0, [0.0, 0.0, 20.0]);
            says.more[game_cue::OTHER as usize] = news as f32;
            for times in 1..3 {
                d.cue(&mut s, &says);
                assert_eq!(s.get(family, 0, trigger), times as f32, "{trigger}");
            }
            assert_eq!(s.get(Family::Claw, 0, "catch"), 0.0);
        }
        // With a car between its fingers it sounds different.
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(
            &mut s,
            &with_boss(game_screen::PLAY, sim_boss::CLAW, 0, 0.0),
            1.0,
        );
        let mut says = cue(sim_event::BOSS, 2, 0.0, [0.0, 0.0, 20.0]);
        says.more[game_cue::OTHER as usize] = sim_boss_news::SLAMS as f32;
        d.cue(&mut s, &says);
        assert_eq!(s.get(Family::Claw, 0, "catch"), 1.0);
    }

    #[test]
    fn people_cheer_for_a_wreck_and_sigh_for_a_bad_driver() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        let mut wreck = |car: i32, by: i32, times: f32| {
            d.cue(
                &mut s,
                &with(sim_event::WRECK, car, by, 0.0, [9.0, 0.0, 0.0]),
            );
            d.played();
            assert_eq!(s.get(Family::Place, 0, "trigger"), times);
            ["joy", "much"].map(|param| s.get(Family::Place, 0, param))
        };
        let [rivals, mine] = [wreck(1, 2, 1.0), wreck(1, 0, 2.0)];
        assert!(rivals[0] == 1.0 && mine[0] == 1.0 && mine[1] > rivals[1]);
        assert_eq!(wreck(3, -1, 3.0)[0], 0.0);
        assert_eq!(wreck(2, 2, 4.0)[0], 0.0);
        // The most for the end, and for a boss that falls.
        let ends = sim_phase::OVER as f32;
        d.cue(&mut s, &cue(sim_event::PHASE, -1, ends, [0.0; 3]));
        assert_eq!(s.get(Family::Place, 0, "trigger"), 5.0);
        assert_eq!(s.get(Family::Place, 0, "much"), 1.0);
        let h = with_boss(game_screen::PLAY, sim_boss::CLAW, 0, 0.0);
        d.frame(&mut s, &h, 1.1);
        let falls = sim_boss_news::FALLS as i32;
        d.cue(&mut s, &with(sim_event::BOSS, -1, falls, 1.0, [0.0; 3]));
        assert_eq!(s.get(Family::Place, 0, "trigger"), 6.0);
    }

    #[test]
    fn a_new_match_leaves_nothing_hanging() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        let shot = (game_hud::SOUND + game_sound::SHOT) as usize;
        h[shot] = 1.0;
        d.frame(&mut s, &h, 1.0);
        assert_eq!(s.get(Family::Flight, 0, "live"), 1.0);
        d.cue(&mut s, &cue(sim_event::EXPLODE, 1, 5.0, [3.0, 0.0, 0.0]));
        assert!(s.get(Family::Weapon, GUNS, "gain") > 0.0);
        h[shot] = 0.0;
        h[game_hud::MATCH as usize] = 2.0;
        d.frame(&mut s, &h, 1.1);
        assert_eq!(s.get(Family::Flight, 0, "live"), 0.0);
        for i in 0..11 {
            assert_eq!(s.get(Family::Weapon, i, "gain"), 0.0);
        }
    }

    #[test]
    fn grinding_along_a_wall_is_not_sixty_crashes() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        for i in 0..60 {
            d.frame(&mut s, &hud(game_screen::PLAY), 1.0 + i as f32 / 60.0);
            d.cue(&mut s, &cue(sim_event::HIT, 0, 4.0, [1.0, 0.0, 0.0]));
        }
        assert!(s.triggers(Family::Impact) <= 8.0);
        // But a real crash comes through at once.
        let before = s.triggers(Family::Impact);
        d.cue(&mut s, &cue(sim_event::HIT, 0, 15.0, [1.0, 0.0, 0.0]));
        assert_eq!(s.triggers(Family::Impact), before + 1.0);
    }

    #[test]
    fn a_loud_sound_takes_a_quiet_ones_voice_and_not_the_other_way() {
        let mut slots = [Slot::default(); 2];
        assert!(choose(&mut slots, 0, 0.0, 1.0, 2.0).is_some());
        assert_eq!(choose(&mut slots, 0, 0.0, 0.1, 0.5), Some(1));
        assert_eq!(choose(&mut slots, 0, 0.1, 0.8, 1.0), Some(1));
        assert_eq!(choose(&mut slots, 0, 0.2, 0.05, 0.3), None);
        assert!(choose(&mut slots, 0, 3.0, 0.05, 0.3).is_some());
    }

    #[test]
    fn the_last_seconds_and_the_countdown_tick_once_each() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        h[game_hud::PHASE as usize] = sim_phase::COUNTDOWN as f32;
        for i in 0..180 {
            h[game_hud::CLOCK as usize] = 3.0 - i as f32 / 60.0;
            d.frame(&mut s, &h, i as f32 / 60.0);
        }
        assert_eq!(s.triggers(Family::Interface), 3.0);
    }

    #[test]
    fn a_wreck_is_heard_once_and_never_waits_for_its_event() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        // On land the bang comes with the explosion. The wreck itself comes later, when all
        // players agree, whatever it was.
        d.cue(&mut s, &cue(sim_event::EXPLODE, 1, 6.0, [20.0, 0.0, 0.0]));
        assert_eq!(s.triggers(Family::Weapon), 1.0);
        for how in 0..16 {
            d.cue(
                &mut s,
                &cue(sim_event::WRECK, 1, how as f32, [20.0, 0.0, 0.0]),
            );
        }
        assert_eq!(s.triggers(Family::Weapon), 1.0);
    }

    #[test]
    fn a_fall_splashes_at_once_and_only_once() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let kinds = |s: &Heard| -> Vec<f32> {
            (GUNS..11)
                .filter(|i| s.get(Family::Weapon, *i, "trigger") > 0.0)
                .map(|i| s.get(Family::Weapon, i, "kind"))
                .collect()
        };
        let drives = hud(game_screen::PLAY);
        let mut falls = drives.clone();
        falls[(game_hud::CARS + game_hud_car::SIZE + game_hud_car::HEALTH) as usize] = 0.0;
        falls[car_at(1, game_sound_car::SUNK)] = 1.0;
        d.frame(&mut s, &drives, 1.0);
        assert_eq!(kinds(&s), []);
        d.frame(&mut s, &falls, 1.02);
        assert_eq!(kinds(&s), [Fire::Splash as u32 as f32]);
        // It lies there; the match takes it back and lets it fall again; the event comes.
        d.frame(&mut s, &falls, 1.04);
        d.frame(&mut s, &drives, 1.06);
        d.frame(&mut s, &falls, 1.10);
        d.cue(&mut s, &cue(sim_event::WRECK, 1, 7.0, [20.0, -9.0, 0.0]));
        assert_eq!(s.triggers(Family::Weapon), 1.0);
        // The next time it is another fall.
        d.frame(&mut s, &drives, 4.0);
        d.frame(&mut s, &falls, 6.0);
        assert_eq!(s.triggers(Family::Weapon), 2.0);

        // A wreck that rolls off the pier has had its bang.
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut lies = falls.clone();
        lies[car_at(1, game_sound_car::SUNK)] = 0.0;
        d.frame(&mut s, &drives, 1.0);
        d.frame(&mut s, &lies, 1.1);
        d.frame(&mut s, &falls, 2.0);
        assert_eq!(s.triggers(Family::Weapon), 0.0);
    }

    #[test]
    fn a_weapon_without_a_sound_is_silent() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        // One that nobody here knows lies in front of a rocket.
        for (i, weapon) in [77, sim_weapon::ROCKET].into_iter().enumerate() {
            h[shot_at(i, game_sound_shot::KIND)] = weapon as f32 + 1.0;
            h[shot_at(i, game_sound_shot::SLOT)] = i as f32;
        }
        d.frame(&mut s, &h, 1.0);
        let live = |s: &Heard| {
            (0..SHOTS)
                .map(|i| s.get(Family::Flight, i, "live"))
                .sum::<f32>()
        };
        assert_eq!(live(&s), 1.0);
        assert_eq!(s.get(Family::Flight, 0, "kind"), Fly::Rocket as u32 as f32);
        let mut launch = cue(sim_event::LAUNCH, 1, 0.0, [3.0, 0.0, 0.0]);
        for (weapon, heard) in [(77.0, 0.0), (-1.0, 0.0), (sim_weapon::SEEKER as f32, 1.0)] {
            launch.more[game_cue::OTHER as usize] = weapon;
            d.cue(&mut s, &launch);
            assert_eq!(s.triggers(Family::Weapon), heard, "{weapon}");
        }
    }

    #[test]
    fn a_warning_waits_for_the_hit_and_the_engines_make_room() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        d.frame(&mut s, &h, 10.0);
        let engine = s.get(Family::Engine, 0, "gain");
        let said = s.triggers(Family::Interface);
        h[game_hud::HEALTH as usize] = 0.3;
        d.frame(&mut s, &h, 10.1);
        d.frame(&mut s, &h, 10.4);
        assert_eq!(s.triggers(Family::Interface), said, "the hit still rings");
        d.frame(&mut s, &h, 10.6);
        assert_eq!(s.triggers(Family::Interface), said + 1.0);
        assert_eq!(s.get(Family::Interface, 1, "kind"), Say::Low as u32 as f32);
        d.frame(&mut s, &h, 10.62);
        assert!(s.get(Family::Engine, 0, "gain") < 0.8 * engine);
        for i in 0..100 {
            d.frame(&mut s, &h, 10.64 + 0.02 * i as f32);
        }
        assert_eq!(s.triggers(Family::Interface), said + 1.0);
        assert!(s.get(Family::Engine, 0, "gain") > 0.95 * engine);

        // Mended before it was said: then it isn't true any more.
        h[game_hud::HEALTH as usize] = 1.0;
        d.frame(&mut s, &h, 13.0);
        h[game_hud::HEALTH as usize] = 0.3;
        d.frame(&mut s, &h, 13.1);
        h[game_hud::HEALTH as usize] = 1.0;
        d.frame(&mut s, &h, 13.2);
        d.frame(&mut s, &h, 14.0);
        assert_eq!(s.triggers(Family::Interface), said + 1.0);

        // Something follows you: said at once, and the engines step back for that as well.
        assert!(s.get(Family::Engine, 0, "gain") > 0.99 * engine);
        h[game_hud::THREAT as usize] = 1.0;
        d.frame(&mut s, &h, 15.0);
        assert_eq!(s.triggers(Family::Interface), said + 2.0);
        assert_eq!(
            s.get(Family::Interface, 1, "kind"),
            Say::Threat as u32 as f32
        );
        d.frame(&mut s, &h, 15.02);
        assert!(s.get(Family::Engine, 0, "gain") < 0.8 * engine);
        for i in 0..100 {
            d.frame(&mut s, &h, 15.04 + 0.02 * i as f32);
        }
        assert_eq!(s.triggers(Family::Interface), said + 2.0);
        assert!(s.get(Family::Engine, 0, "gain") > 0.95 * engine);
    }

    #[test]
    fn who_comes_back_to_the_page_isnt_told_the_same_again() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        h[game_hud::MATCH as usize] = 1.0;
        h[game_hud::HEALTH as usize] = 0.3;
        h[game_hud::HEAT as usize] = 0.9;
        h[game_hud::LEADER as usize] = 0.0;
        h[game_hud::THREAT as usize] = 1.0;
        d.frame(&mut s, &h, 10.0);
        d.frame(&mut s, &h, 11.0);
        assert_eq!(s.triggers(Family::Interface), 4.0);
        d.leave(&mut s);
        d.frame(&mut s, &h, 20.0);
        assert_eq!(s.triggers(Family::Interface), 4.0);

        h[game_hud::SCREEN as usize] = game_screen::RESULTS as f32;
        d.frame(&mut s, &h, 21.0);
        d.leave(&mut s);
        d.frame(&mut s, &h, 30.0);
        assert_eq!(s.triggers(Family::Interface), 5.0);
        // The next match has results of its own.
        h[game_hud::MATCH as usize] = 2.0;
        d.frame(&mut s, &h, 31.0);
        assert_eq!(s.triggers(Family::Interface), 6.0);
    }

    #[test]
    fn every_burst_of_a_volley_is_heard() {
        // Five skyrockets, one after the other, and the car they wreck.
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        for i in 0..5 {
            d.frame(&mut s, &hud(game_screen::PLAY), 1.1 + 0.16 * i as f32);
            let at = [10.0 + i as f32, 0.0, 3.0];
            let mut burst = cue(sim_event::EXPLODE, 1, 4.0, at);
            burst.more[game_cue::OTHER as usize] = sim_how::SKYROCKET as f32;
            d.cue(&mut s, &burst);
        }
        d.cue(&mut s, &cue(sim_event::EXPLODE, 1, 6.0, [12.0, 0.0, 3.0]));
        assert_eq!(s.triggers(Family::Weapon), 6.0);
        let voices = (GUNS..11).filter(|i| s.get(Family::Weapon, *i, "trigger") == 1.0);
        assert_eq!(voices.count(), 6, "each has a voice to itself");
        let stars =
            (GUNS..11).filter(|i| s.get(Family::Weapon, *i, "kind") == Fire::Stars as u32 as f32);
        assert_eq!(stars.count(), 5, "and the car has no stars");
    }

    #[test]
    fn fireworks_from_a_roof_leave_room() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        for i in 0..10 {
            d.frame(&mut s, &hud(game_screen::PLAY), 1.0 + i as f32 / 15.0);
            let star = with(
                sim_event::EXPLODE,
                1,
                sim_how::ROOF as i32,
                2.5,
                [12.0, 0.0, 0.0],
            );
            d.cue(&mut s, &star);
        }
        assert_eq!(s.triggers(Family::Weapon), 10.0, "all of them burst");
        let has = |s: &Heard, kind: Fire| {
            (GUNS..11).any(|i| s.get(Family::Weapon, i, "kind") == kind as u32 as f32)
        };
        d.cue(&mut s, &with(sim_event::CHEW, 0, 1, 0.0, [0.0; 3]));
        assert!(has(&s, Fire::Chew), "my jaws");
        let rocket = with(
            sim_event::LAUNCH,
            0,
            sim_weapon::ROCKET as i32,
            1.0,
            [0.0; 3],
        );
        d.cue(&mut s, &rocket);
        assert!(has(&s, Fire::Rocket), "my rocket");
    }

    #[test]
    fn lightning_jumps_from_car_to_car() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        // It goes past me, 5 m to the side, and on from where it ended.
        let bolt = |d: &mut Director, s: &mut Heard, at: V3, normal: V3| {
            let mut zap = cue(sim_event::ZAP, 1, 10.0, at);
            for (i, x) in normal.into_iter().enumerate() {
                zap.more[game_cue::NORMAL as usize + i] = x;
            }
            d.cue(s, &zap);
        };
        let ahead = [0.0, 0.0, 1.0];
        bolt(&mut d, &mut s, [5.0, 0.0, -7.0], ahead);
        bolt(&mut d, &mut s, [5.0, 0.0, 3.0], ahead);
        let power = |s: &Heard, i| s.get(Family::Weapon, GUNS + i, "power");
        assert_eq!((power(&s, 0), power(&s, 1)), (0.0, 1.0));
        // Heard where it is closest, which is neither of its ends.
        let place = s.places[&(Family::Weapon as usize, GUNS)];
        assert!((place[2] + BEHIND).abs() < 0.6, "{place:?}");
        // Another one, in the same moment or later, begins anew.
        bolt(&mut d, &mut s, [-9.0, 0.0, 3.0], ahead);
        d.frame(&mut s, &hud(game_screen::PLAY), 1.1);
        bolt(&mut d, &mut s, [-9.0, 0.0, 13.0], ahead);
        assert_eq!((power(&s, 2), power(&s, 3)), (0.0, 0.0));
    }

    #[test]
    fn who_is_caught_in_gum_hears_it_right_there() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        let mut stick = cue(sim_event::STICK, 1, sim_weapon::GUM as f32, [0.0, 0.0, 2.0]);
        // On the road, on me, and on somebody else.
        for (i, (other, power, near)) in [(-1.0, 0.0, 0.0), (0.0, 1.0, 1.0), (2.0, 1.0, 0.0)]
            .into_iter()
            .enumerate()
        {
            stick.more[game_cue::OTHER as usize] = other;
            d.cue(&mut s, &stick);
            let get = |param| s.get(Family::Weapon, GUNS + i, param);
            assert_eq!(get("kind"), Fire::Splat as u32 as f32);
            assert_eq!((get("power"), get("near")), (power, near), "{other}");
        }
    }

    #[test]
    fn a_skyrocket_whistles_lower_as_it_comes_down() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        h[shot_at(0, game_sound_shot::KIND)] = sim_weapon::SKYROCKET as f32 + 1.0;
        let mut last = -1.0;
        for (i, up) in [15.0, 0.0, -15.0].into_iter().enumerate() {
            h[shot_at(0, game_sound_shot::VELOCITY) + 1] = up;
            d.frame(&mut s, &h, 1.0 + 0.1 * i as f32);
            let close = s.get(Family::Flight, 0, "close");
            assert!(close > last, "{up}: {close}");
            last = close;
        }
    }

    /// An event with something in `other`.
    fn with(kind: u32, car: i32, other: i32, value: f32, at: V3) -> Cue {
        let mut cue = cue(kind, car, value, at);
        cue.more[game_cue::OTHER as usize] = other as f32;
        cue
    }

    #[test]
    fn a_rope_snaps_and_a_chain_rattles() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        let at = [4.0, 0.0, 3.0];
        let ball = car_special::BALL as i32;
        let harpoon = car_special::HARPOON as i32;
        // Car 1 swings a ball, car 2 has me on its rope; a parry gives car 1 a rope later.
        d.cue(&mut s, &with(sim_event::SPECIAL, 1, ball, 0.0, at));
        d.cue(&mut s, &with(sim_event::SPECIAL, 2, harpoon, 0.0, at));
        d.cue(&mut s, &with(sim_event::HOOK, 2, 0, 0.0, at));
        assert_eq!(s.get(Family::Weapon, GUNS + 2, "near"), 1.0, "it holds me");
        d.cue(&mut s, &with(sim_event::LOOSE, 1, -1, 0.0, at));
        d.cue(&mut s, &with(sim_event::LOOSE, 2, -1, 0.0, at));
        d.cue(&mut s, &with(sim_event::HOOK, 1, 3, 0.0, at));
        d.cue(&mut s, &with(sim_event::LOOSE, 1, -1, 0.0, at));
        let power = |i| s.get(Family::Weapon, GUNS + i, "power");
        assert_eq!((power(3), power(4), power(6)), (1.0, 0.0, 0.0));
    }

    #[test]
    fn a_ball_that_drags_along_is_not_sixty_blows() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        for i in 0..60 {
            d.frame(&mut s, &hud(game_screen::PLAY), 1.0 + i as f32 / 60.0);
            let speed = if i % 2 == 0 { 1.0 } else { 3.0 };
            let at = [4.0, 0.0, 3.0];
            d.cue(&mut s, &with(sim_event::BALL, 1, -1, speed, at));
        }
        let blows = s.triggers(Family::Weapon);
        assert!((3.0..=8.0).contains(&blows), "{blows}");
    }

    /// The numbers of the Ferris wheel: where it is, whether, and how fast it rolls.
    fn with_wheel(screen: u32, numbers: [f32; 5]) -> Vec<f32> {
        let mut h = hud(screen);
        let wheel = (game_hud::SOUND + game_sound::WHEEL) as usize;
        h[wheel..wheel + 5].copy_from_slice(&numbers);
        h
    }

    #[test]
    fn the_wheel_is_heard_where_it_is_and_where_it_sank() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let get = |s: &Heard, what| s.get(Family::Wheel, 0, what);
        let place = (Family::Wheel as usize, 0);
        d.frame(
            &mut s,
            &with_wheel(game_screen::PLAY, [0.0, 17.5, 60.0, 1.0, 0.0]),
            1.0,
        );
        let far = get(&s, "gain");
        assert_eq!(get(&s, "rolls"), 0.0);
        d.frame(
            &mut s,
            &with_wheel(game_screen::PLAY, [0.0, 11.0, 14.0, 1.0, 14.0]),
            1.1,
        );
        assert_eq!(
            (get(&s, "rolls"), s.places[&place]),
            (14.0, [0.0, 11.0, 14.0])
        );
        assert!(get(&s, "gain") > 1.5 * far);
        assert!(s.get(Family::Music, 0, "duck") > 0.5, "the band makes room");
        // It has sunk. What still splashes does it there.
        d.frame(&mut s, &with_wheel(game_screen::PLAY, [0.0; 5]), 1.2);
        assert_eq!(
            (get(&s, "rolls"), s.places[&place]),
            (0.0, [0.0, 11.0, 14.0])
        );
        assert!(get(&s, "gain") > 0.0);
    }

    #[test]
    fn each_news_of_the_wheel_is_heard_once() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(
            &mut s,
            &with_wheel(game_screen::PLAY, [0.0, 17.5, 30.0, 1.0, 0.0]),
            1.0,
        );
        let engine = s.get(Family::Engine, 0, "gain");
        for (news, trigger, number, value) in [
            (sim_wheel_news::HURT, "ping", "left", 0.4),
            (sim_wheel_news::BREAKS, "groan", "lasts", 1.33),
            (sim_wheel_news::LANDS, "land", "force", 14.0),
            (sim_wheel_news::CRASHES, "crash", "force", 14.5),
            (sim_wheel_news::SPLASHES, "splash", "force", 8.0),
        ] {
            let at = [0.0, 6.0, 30.0];
            d.cue(&mut s, &with(sim_event::WHEEL, 1, news as i32, value, at));
            assert_eq!(s.get(Family::Wheel, 0, trigger), 1.0, "{trigger}");
            assert_eq!(s.get(Family::Wheel, 0, number), value, "{trigger}");
        }
        d.cue(&mut s, &with(sim_event::WHEEL, 1, 9, 1.0, [0.0; 3]));
        d.frame(
            &mut s,
            &with_wheel(game_screen::PLAY, [0.0, 11.0, 30.0, 1.0, 0.0]),
            1.01,
        );
        let pressed = s.get(Family::Engine, 0, "gain");
        assert!(pressed < 0.85 * engine, "{pressed} {engine}");
        // A pause ends what rings.
        let stills = s.get(Family::Wheel, 0, "still");
        d.frame(
            &mut s,
            &with_wheel(game_screen::PAUSED, [0.0, 11.0, 30.0, 1.0, 9.0]),
            1.02,
        );
        assert!(s.get(Family::Wheel, 0, "still") > stills);
        assert_eq!(s.get(Family::Wheel, 0, "rolls"), 0.0);
    }

    #[test]
    fn the_trams_warnings_are_as_loud_as_ever_right_after_a_pause() {
        // No event tells of its bell and its horn.
        let gain = |pause: bool| {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let mut h = hud(game_screen::PLAY);
            let tram = (game_hud::SOUND + game_sound::TRAM) as usize;
            h[tram..tram + 5].copy_from_slice(&[60.0, 108.0, 132.0, 2.0, -24.0]);
            d.frame(&mut s, &h, 1.0);
            if pause {
                h[game_hud::SCREEN as usize] = game_screen::PAUSED as f32;
                d.frame(&mut s, &h, 1.5);
                h[game_hud::SCREEN as usize] = game_screen::PLAY as f32;
            }
            d.frame(&mut s, &h, 2.0);
            let get = |what| s.get(Family::Tram, 0, what);
            (get("gain"), get("bell"))
        };
        assert!(gain(false).0 > 0.0);
        assert_eq!(gain(false), gain(true));
    }

    #[test]
    fn the_tram_rings_at_its_gate_and_passes_where_it_is_nearest() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let get = |s: &Heard, what| s.get(Family::Tram, 0, what);
        let mut now = 1.0;
        // Along X, in front of me: from the gate at 60, 24 m long.
        let mut is = |s: &mut Heard, nose: f32, until: f32, speed: f32| {
            let mut h = hud(game_screen::PLAY);
            // Some metres beside the rails, and I stand still.
            for z in [2, 5] {
                h[game_hud::SOUND as usize + z] -= 6.0;
            }
            h[(game_hud::SOUND + game_sound::ARENA) as usize] = arena::NEON_MILE as f32;
            let tram = (game_hud::SOUND + game_sound::TRAM) as usize;
            h[tram..tram + 5].copy_from_slice(&[60.0, nose, nose + 24.0, until, speed]);
            now += 0.1;
            d.frame(s, &h, now);
            s.places
                .get(&(Family::Tram as usize, 0))
                .map_or(0.0, |at| at[0])
        };
        is(&mut s, 0.0, 0.0, 0.0);
        assert_eq!((get(&s, "bell"), get(&s, "rolls")), (0.0, 0.0));
        assert_eq!(s.get(Family::Place, 0, "where"), 1.0);
        let at = is(&mut s, 108.0, 2.0, -24.0);
        assert_eq!((at, get(&s, "bell"), get(&s, "rolls")), (60.0, 1.0, 0.0));
        assert_eq!(get(&s, "comes"), 0.5);
        let at = is(&mut s, 40.0, -0.8, -24.0);
        assert!((at - 40.0).abs() < 1.0, "{at}");
        assert_eq!((get(&s, "bell"), get(&s, "rolls")), (0.0, 24.0));
        let (far, higher) = (get(&s, "gain"), get(&s, "doppler"));
        let at = is(&mut s, -12.0, -3.0, -24.0);
        assert!(at.abs() < 1.0 && get(&s, "gain") > 1.4 * far, "{at}");
        is(&mut s, -60.0, -5.0, -24.0);
        assert!(higher > 1.05 && get(&s, "doppler") < 0.95);
        is(&mut s, 0.0, 0.0, 0.0);
        assert_eq!((get(&s, "comes"), get(&s, "rolls")), (0.0, 0.0));
    }

    fn crane(at: V3, until: f32, holds: f32) -> Vec<f32> {
        let mut h = hud(game_screen::PLAY);
        h[(game_hud::SOUND + game_sound::ARENA) as usize] = arena::DRYDOCK as f32;
        let crane = (game_hud::SOUND + game_sound::CRANE) as usize;
        h[crane..crane + 5].copy_from_slice(&[at[0], at[1], at[2], until, holds]);
        h
    }

    /// `news`: strikes, way, until, blows, rain.
    fn storm(on: usize, at: V3, news: [f32; 5]) -> Vec<f32> {
        let mut h = hud(game_screen::PLAY);
        h[(game_hud::SOUND + game_sound::ARENA) as usize] = arena::GLADEPORT as f32;
        let storm = (game_hud::SOUND + game_sound::STORM) as usize;
        h[storm..storm + 3].copy_from_slice(&at);
        h[storm + game_sound_storm::ON as usize] = on as f32;
        h[storm + 4..storm + 9].copy_from_slice(&news);
        h
    }

    #[test]
    fn one_hears_when_the_wind_carries() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let wind = |s: &Heard, what| s.get(Family::Storm, 0, what);
        let mut now = 1.0;
        let mut goes = |s: &mut Heard, news: [f32; 5]| {
            now += 1.0;
            d.frame(s, &storm(0, [0.0; 3], news), now);
            (wind(s, "wind"), wind(s, "howls"))
        };
        assert_eq!(goes(&mut s, [0.0, 0.0, 0.0, 0.0, 0.3]), (0.0, 0.0));
        assert_eq!(s.get(Family::Place, 0, "where"), 3.0);
        assert_eq!(s.get(Family::Place, 0, "under"), 0.0);
        // It comes closer and closer, but it howls only when it blows; and no longer when a
        // jump isn't worth it any more.
        let far = goes(&mut s, [0.0, 0.0, 3.9, 0.0, 0.3]);
        let near = goes(&mut s, [0.0, 0.0, 0.1, 0.0, 0.5]);
        assert!(0.1 < far.0 && far.0 < near.0 && near.0 <= 0.5);
        assert_eq!((far.1, near.1), (0.0, 0.0));
        assert_eq!(goes(&mut s, [0.0, 0.0, 0.0, 9.0, 1.0]), (1.0, 1.0));
        assert!(goes(&mut s, [0.0, 0.0, 0.0, 0.2, 1.0]).1 < 0.5);
        // I look along +Z. What blows to +X comes from there, and the other way round.
        let quarter = core::f32::consts::FRAC_PI_2;
        let mut sides = [quarter, -quarter].map(|way| {
            goes(&mut s, [0.0, way, 0.0, 9.0, 1.0]);
            s.places[&(Family::Storm as usize, 0)][0]
        });
        assert!(sides[0] < -3.0 && sides[1] > 3.0, "{sides:?}");
        // Under a roof there is less of it.
        let open = wind(&s, "gain");
        goes(&mut s, [0.0, 0.0, 0.0, 9.0, 0.0]);
        assert_eq!(s.get(Family::Place, 0, "under"), 1.0);
        assert!(wind(&s, "gain") < 0.6 * open);
        // In the air it is all around me: if it is me who is up there.
        for (car, carries) in [(0, 1.0), (1, 0.0)] {
            let mut h = storm(0, [0.0; 3], [0.0, 0.0, 0.0, 9.0, 1.0]);
            h[car_at(car, game_sound_car::WHEELS)] = 0.0;
            now += 1.0;
            d.frame(&mut s, &h, now);
            assert_eq!(wind(&s, "carries"), carries, "{car}");
        }
        sides[0] = wind(&s, "still");
        let mut h = storm(0, [0.0; 3], [0.0, 0.0, 0.0, 9.0, 1.0]);
        h[game_hud::SCREEN as usize] = game_screen::PAUSED as f32;
        d.frame(&mut s, &h, now + 1.0);
        assert_eq!((wind(&s, "wind"), wind(&s, "howls")), (0.0, 0.0));
        assert!(wind(&s, "still") > sides[0]);
    }

    #[test]
    fn one_hears_whom_the_lightning_is_on() {
        let bolt = |s: &Heard, what| s.get(Family::Storm, 1, what);
        let (mut d, mut s) = (Director::default(), Heard::default());
        let there = [20.0, 5.0, 0.0];
        let on = |car: usize, strikes: f32| storm(car + 1, there, [strikes, 0.0, 0.0, 3.0, 1.0]);
        d.frame(&mut s, &on(1, 2.9), 1.0);
        let place = |s: &Heard| s.places[&(Family::Storm as usize, 1)];
        assert_eq!((bolt(&s, "mine"), bolt(&s, "hop")), (0.0, 0.0));
        assert_eq!(place(&s), there);
        let (early, theirs) = (bolt(&s, "charge"), bolt(&s, "gain"));
        assert!(early > 0.0 && d.pressed == 0.0);
        // Now I am the highest. The match says so without an event, and can take it back.
        d.frame(&mut s, &on(0, 1.0), 1.1);
        assert_eq!((bolt(&s, "mine"), bolt(&s, "hop")), (1.0, 1.0));
        assert!(bolt(&s, "charge") > early && bolt(&s, "gain") > 1.1 * theirs);
        assert!(d.pressed > 0.0 && d.bows > 0.0);
        d.frame(&mut s, &storm(0, [0.0; 3], [0.0, 0.0, 0.0, 3.0, 1.0]), 1.2);
        assert_eq!((bolt(&s, "charge"), bolt(&s, "hop")), (0.0, 1.0));
        // Only I must get down: not whom I watch, and nobody on the title.
        for (screen, watched, mine) in [
            (game_screen::PLAY, 1, 1.0),
            (game_screen::PLAY, 0, 1.0),
            (game_screen::TITLE, 0, 0.0),
            (game_screen::RESULTS, 0, 0.0),
        ] {
            let mut h = on(0, 0.5);
            h[game_hud::SCREEN as usize] = screen as f32;
            h[(game_hud::SOUND + game_sound::WATCHED) as usize] = watched as f32;
            d.frame(&mut s, &h, 1.3);
            assert_eq!(bolt(&s, "mine"), mine, "{screen} {watched}");
            let mut other = on(1, 0.5);
            other[(game_hud::SOUND + game_sound::WATCHED) as usize] = 1.0;
            d.frame(&mut s, &other, 1.4);
            assert_eq!(bolt(&s, "mine"), 0.0, "{screen} {watched}");
        }
    }

    #[test]
    fn it_strikes_later_and_duller_far_away() {
        let bolt = |s: &Heard, what| s.get(Family::Storm, 1, what);
        let calm = storm(0, [0.0; 3], [0.0, 0.0, 0.0, 0.0, 0.3]);
        let strikes = |car: i32, far: f32| {
            let (mut d, mut s) = (Director::default(), Heard::default());
            d.frame(&mut s, &calm, 1.0);
            let at = add_scaled(d.ear, far, [0.0, 0.0, 1.0]);
            d.cue(&mut s, &cue(sim_event::BOLT, car, 0.0, at));
            assert_eq!(bolt(&s, "strike"), 1.0);
            assert_eq!(bolt(&s, "mast"), f32::from(car < 0));
            // It goes on rolling from there.
            let was = ["gain", "air"].map(|what| bolt(&s, what));
            d.frame(&mut s, &calm, 1.1);
            assert_eq!(was, ["gain", "air"].map(|what| bolt(&s, what)));
            (was[0], was[1], bolt(&s, "after"), d.pressed)
        };
        let (near, far) = (strikes(1, 6.0), strikes(-1, 80.0));
        assert!(near.0 > 2.0 * far.0 && near.1 < far.1 && near.3 > 4.0 * far.3);
        assert!(near.2 < 0.03 && (far.2 - 0.233).abs() < 0.01, "{}", far.2);
    }

    #[test]
    fn a_bog_is_no_sea() {
        for (arena, fire) in [
            (arena::GLADEPORT, [Fire::Bog, Fire::Maw]),
            (0, [Fire::Splash, Fire::Splash]),
        ] {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let mut h = storm(0, [0.0; 3], [0.0, 0.0, 0.0, 0.0, 0.3]);
            h[(game_hud::SOUND + game_sound::ARENA) as usize] = arena as f32;
            d.frame(&mut s, &h, 1.0);
            h[(game_hud::CARS + game_hud_car::SIZE + game_hud_car::HEALTH) as usize] = 0.0;
            h[car_at(1, game_sound_car::SUNK)] = 1.0;
            d.frame(&mut s, &h, 1.02);
            let at = [20.0, -3.0, 0.0];
            for how in [sim_how::FALL, sim_how::ROOF] {
                d.cue(&mut s, &cue(sim_event::WRECK, 1, how as f32, at));
            }
            let mut kinds: Vec<_> = (GUNS..11)
                .filter(|i| s.get(Family::Weapon, *i, "trigger") > 0.0)
                .map(|i| s.get(Family::Weapon, i, "kind"))
                .collect();
            kinds.sort_by(f32::total_cmp);
            let mut wants = fire.map(|kind| kind as u32 as f32).to_vec();
            wants.dedup();
            assert_eq!(kinds, wants);
            // And the people have seen both.
            assert_eq!(s.get(Family::Place, 0, "trigger"), 2.0);
        }
    }

    /// The time goes on with every block for the loudspeakers, so that on a fast screen two
    /// frames can come at the same time.
    #[test]
    fn the_crane_sounds_as_fast_as_it_is_on_every_screen() {
        for (screen, blocks) in [(60.0, 375.0), (144.0, 100.0), (240.0, 100.0), (60.0, 47.0)] {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let (mut sum, mut count) = (0.0, 0.0);
            for i in 0..(3.0 * screen) as u32 {
                let t = i as f32 / screen;
                let x = 20.0 * (t * 60.0 + 0.01).floor() / 60.0; // 20 m/s in the match's steps
                let now = 1.0 + (t * blocks).floor() / blocks;
                d.frame(&mut s, &crane([x, 21.0, 0.0], 0.0, 0.0), now);
                if t > 1.0 {
                    sum += s.get(Family::Crane, 0, "runs");
                    count += 1.0;
                }
            }
            let mean = sum / count;
            assert!((mean - 20.0).abs() < 1.0, "{screen} Hz: {mean} m/s");
        }
    }

    #[test]
    fn the_crane_warns_at_its_mark_and_works_where_its_magnet_is() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let magnet = |s: &Heard, what| s.get(Family::Crane, 0, what);
        let mark = |s: &Heard, what| s.get(Family::Crane, 1, what);
        let mut now = 1.0;
        let mut goes = |d: &mut Director, s: &mut Heard, h: &[f32]| {
            now += 1.0 / 60.0;
            d.frame(s, h, now);
        };
        // It comes, ten metres a second.
        for i in 0..60 {
            let x = -20.0 + i as f32 / 6.0;
            goes(&mut d, &mut s, &crane([x, 21.0, 0.0], 0.0, 0.0));
        }
        assert_eq!(s.get(Family::Place, 0, "where"), 2.0);
        assert!(
            (magnet(&s, "runs") - 10.0).abs() < 0.2,
            "{}",
            magnet(&s, "runs")
        );
        assert_eq!((magnet(&s, "live"), mark(&s, "warns")), (0.0, 0.0));
        // The mark is not where the magnet is yet, and I don't stand on it.
        let there = [0.0, 0.0, 30.0];
        d.cue(&mut s, &cue(sim_event::CRANE, -1, 4.0, there));
        goes(&mut d, &mut s, &crane([-10.0, 21.0, 0.0], 1.0, 0.0));
        assert_eq!(s.places[&(Family::Crane as usize, 1)], there);
        assert_eq!(mark(&s, "warns"), 0.75);
        let (far, bows) = (mark(&s, "gain"), d.bows);
        // But now I do: louder, and the music makes room.
        d.cue(&mut s, &cue(sim_event::CRANE, -1, 4.0, [0.0; 3]));
        goes(&mut d, &mut s, &crane([0.0, 21.0, 0.0], 0.2, 0.0));
        assert!(mark(&s, "gain") > 2.0 * far && d.bows > bows + 0.5);
        assert_eq!(magnet(&s, "live"), 1.0);
        // It has me, and lets me fall.
        d.cue(&mut s, &cue(sim_event::GRAB, 0, 0.0, [0.0; 3]));
        assert_eq!((magnet(&s, "grab"), magnet(&s, "catch")), (1.0, 1.0));
        goes(&mut d, &mut s, &crane([0.0, 5.0, 0.0], 0.0, 2.0));
        assert_eq!((magnet(&s, "holds"), mark(&s, "warns")), (1.0, 0.0));
        assert!(magnet(&s, "lifts") < 0.0);
        let drops = magnet(&s, "drop");
        goes(&mut d, &mut s, &crane([0.0, 7.0, 0.0], 0.0, 0.0));
        assert_eq!(magnet(&s, "drop"), drops + 1.0);
        assert_eq!((magnet(&s, "holds"), magnet(&s, "live")), (0.0, 0.0));
        // Down on nobody, and in a pause all of it stands still. Nothing falls then.
        d.cue(&mut s, &cue(sim_event::GRAB, -1, 0.0, [0.0; 3]));
        assert_eq!((magnet(&s, "grab"), magnet(&s, "catch")), (2.0, 0.0));
        goes(&mut d, &mut s, &crane([0.0, 7.0, 0.0], 0.0, 2.0));
        let mut h = crane([0.0, 9.0, 0.0], 0.5, 0.0);
        h[game_hud::SCREEN as usize] = game_screen::PAUSED as f32;
        let stills = magnet(&s, "still");
        goes(&mut d, &mut s, &h);
        assert!(magnet(&s, "still") > stills);
        assert_eq!(magnet(&s, "drop"), drops + 1.0);
        for what in ["runs", "lifts", "live", "holds"] {
            assert_eq!(magnet(&s, what), 0.0, "{what}");
        }
        assert_eq!(mark(&s, "warns"), 0.0);
    }

    #[test]
    fn a_wave_is_heard_where_it_is_nearest_and_a_whirlpool_in_its_middle() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let get = |s: &Heard, what| s.get(Family::Water, 2, what);
        let place = |s: &Heard| s.places[&(Family::Water as usize, 2)];
        let water = |x: f32| {
            let mut h = hud(game_screen::PLAY);
            h[car_at(2, game_sound_car::WATER)] = x;
            h
        };
        d.frame(&mut s, &water(0.0), 1.0);
        let ear = d.ear;
        let at = add_scaled([ear[0], 0.0, ear[2]], 20.0, [1.0, 0.0, 0.0]);
        let wave = car_special::WIPEOUT as i32;
        d.cue(&mut s, &with(sim_event::SPECIAL, 2, wave, 0.0, at));
        assert_eq!((get(&s, "wave"), get(&s, "pool")), (0.0, 0.0));
        // It comes to me, and has passed me.
        let mut gains = Vec::new();
        for (i, front) in [5.0, 20.0, 30.0].into_iter().enumerate() {
            d.frame(&mut s, &water(front), 1.1 + 0.1 * i as f32);
            assert!((place(&s)[0] - (at[0] - front)).abs() < 0.01);
            assert!(get(&s, "wave") > 0.4);
            gains.push(get(&s, "gain"));
        }
        assert!(gains[1] > 1.5 * gains[0] && gains[1] > 1.3 * gains[2]);
        // A whirlpool stays where it is.
        d.frame(&mut s, &water(0.0), 1.4);
        let pool = car_special::UNDERTOW as i32;
        d.cue(&mut s, &with(sim_event::SPECIAL, 2, pool, 0.0, at));
        d.frame(&mut s, &water(-0.7), 1.5);
        assert_eq!((get(&s, "wave"), get(&s, "pool")), (0.0, 0.7));
        assert_eq!(place(&s), at);
        // A pause ends it.
        let stills = get(&s, "still");
        let mut paused = water(-0.7);
        paused[game_hud::SCREEN as usize] = game_screen::PAUSED as f32;
        d.frame(&mut s, &paused, 1.6);
        assert!(get(&s, "still") > stills);
        assert_eq!(get(&s, "pool"), 0.0);
    }

    #[test]
    fn a_wave_is_heard_at_its_car_if_nobody_said_where() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        d.frame(&mut s, &h, 0.9);
        // The first one was elsewhere, and is over.
        let wave = car_special::WIPEOUT as i32;
        d.cue(
            &mut s,
            &with(sim_event::SPECIAL, 2, wave, 0.0, [70.0, 0.0, 0.0]),
        );
        h[car_at(2, game_sound_car::WATER)] = -0.9;
        d.frame(&mut s, &h, 1.0);
        let place = |s: &Heard| s.places[&(Family::Water as usize, 2)];
        assert_eq!(place(&s)[0], 70.0);
        let at = car_at(2, game_sound_car::AT);
        for (i, before) in [0.0, -0.9].into_iter().enumerate() {
            h[at] = 5.0 + i as f32;
            for water in [before, -0.1] {
                h[car_at(2, game_sound_car::WATER)] = water;
                d.frame(&mut s, &h, 2.0 + i as f32);
            }
            assert_eq!(place(&s)[..], h[at..at + 3], "after {before}");
        }
    }

    #[test]
    fn the_loudest_cheers_are_mine() {
        // Car 1 wrecked me, and I watch it. On the title a bot drives the car I would have.
        for (screen, watched, by, praise) in [
            (game_screen::PLAY, 0, 0, true),
            (game_screen::PLAY, 1, 0, true), // my last rocket still got one
            (game_screen::PLAY, 1, 1, false),
            (game_screen::TITLE, 0, 0, false),
            (game_screen::RESULTS, 0, 0, false),
        ] {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let mut h = hud(screen);
            h[(game_hud::SOUND + game_sound::WATCHED) as usize] = watched as f32;
            d.frame(&mut s, &h, 1.0);
            d.cue(&mut s, &with(sim_event::WRECK, 2, by, 0.0, [9.0, 0.0, 0.0]));
            assert_eq!(
                s.get(Family::Place, 0, "trigger"),
                1.0,
                "a wreck is a wreck"
            );
            let much = s.get(Family::Place, 0, "much");
            assert_eq!(much > 0.6, praise, "screen {screen}, {by} did it: {much}");
        }
    }

    #[test]
    fn what_came_off_a_car_lands_piece_by_piece() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        let lands = |made_of: u32, speed: f32| {
            let crate_or_bin = made_of < game_sound_of::PANEL;
            let what = if crate_or_bin {
                sim_event::PROP
            } else {
                game_cue::BOUNCE
            };
            let mut cue = cue(what, -1, speed, [3.0, 0.0, 3.0]);
            cue.more[game_cue::MADE_OF as usize] = made_of as f32;
            cue
        };
        let kinds = [
            game_sound_of::PANEL,
            game_sound_of::BUMPER,
            game_sound_of::TYRE,
        ];
        // Six pieces in one moment, two of each: both panels are one sound, but no panel
        // takes the sound from a wheel, or from a crate that is knocked then.
        for kind in kinds.into_iter().chain(kinds) {
            d.cue(&mut s, &lands(kind, 6.0));
        }
        d.cue(&mut s, &lands(game_sound_of::CRATE, 6.0));
        assert_eq!(s.triggers(Family::Impact), 4.0);
        let voices = FAMILIES[Family::Impact as usize].voices;
        for kind in kinds {
            assert!((0..voices).any(|i| s.get(Family::Impact, i, "kind") == kind as f32));
        }
    }

    #[test]
    fn what_came_off_a_car_leaves_room_for_a_crash() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        let lands = |made_of: u32, speed: f32| {
            let crate_or_bin = made_of < game_sound_of::PANEL;
            let what = if crate_or_bin {
                sim_event::PROP
            } else {
                game_cue::BOUNCE
            };
            let mut cue = cue(what, -1, speed, [3.0, 0.0, 3.0]);
            cue.more[game_cue::MADE_OF as usize] = made_of as f32;
            cue
        };
        // Wreck after wreck, for a second.
        for i in 0..7 {
            d.frame(&mut s, &hud(game_screen::PLAY), 1.0 + 0.15 * i as f32);
            for kind in [
                game_sound_of::PANEL,
                game_sound_of::BUMPER,
                game_sound_of::TYRE,
            ] {
                d.cue(&mut s, &lands(kind, 10.0));
            }
        }
        assert_eq!(s.triggers(Family::Impact), 21.0, "all of them land");
        d.cue(&mut s, &lands(game_sound_of::CRATE, 9.0));
        assert_eq!(s.triggers(Family::Impact), 22.0, "and then a crate");
    }

    #[test]
    fn a_car_that_just_misses_me_is_heard_where_it_goes_by() {
        // Seen from behind me, along +Z, +X is on the left.
        for (x, speed) in [(-2.5, 20.0), (2.5, 45.0)] {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let mut h = hud(game_screen::PLAY);
            let me = v3(&h[car_at(0, game_sound_car::AT)..]);
            for (car, place) in [(1, 30.0), (2, 1.0)] {
                h[car_at(car, game_sound_car::AT)] = me[0] + x;
                h[car_at(car, game_sound_car::AT) + 2] = me[2] + place;
            }
            h[car_at(2, game_sound_car::VELOCITY) + 2] = -speed;
            d.frame(&mut s, &h, 1.0);
            let miss = |car: i32, other: u32| with(sim_event::CLOSE, car, other as i32, 2.7, me);
            // Two others miss each other: that is theirs. Then it misses me, and that is one sound.
            d.cue(&mut s, &miss(1, 2));
            d.cue(&mut s, &miss(2, 0));
            assert_eq!(s.triggers(Family::Weapon), 0.0);
            d.cue(&mut s, &miss(0, 2));
            assert_eq!(s.triggers(Family::Weapon), 1.0);
            let index = (GUNS..11)
                .find(|i| s.get(Family::Weapon, *i, "trigger") > 0.0)
                .unwrap();
            assert_eq!(
                s.get(Family::Weapon, index, "kind"),
                Fire::Close as u32 as f32
            );
            let fast = s.get(Family::Weapon, index, "power") * 50.0;
            assert!((fast - speed).abs() < 0.1, "{fast} {speed}");
            let place = s.places[&(Family::Weapon as usize, index)];
            assert!((place[0] - d.ear[0]) * x > 1.0, "{place:?}");
        }
    }

    #[test]
    fn the_gulp_is_for_my_own_turbo() {
        // On the title a bot drives the car I would have.
        for (screen, watched, gulps) in [
            (game_screen::PLAY, 0, 1.0),
            (game_screen::PLAY, 1, 0.0), // it wrecked me, and I watch it
            (game_screen::TITLE, 0, 0.0),
            (game_screen::RESULTS, 0, 0.0),
        ] {
            let (mut d, mut s) = (Director::default(), Heard::default());
            let mut h = hud(screen);
            h[(game_hud::SOUND + game_sound::WATCHED) as usize] = watched as f32;
            d.frame(&mut s, &h, 1.0);
            let at = v3(&h[car_at(watched, game_sound_car::AT)..]);
            let miss = with(sim_event::CLOSE, watched as i32, 2, 2.7, at);
            d.cue(&mut s, &miss);
            let index = (GUNS..11)
                .find(|i| s.get(Family::Weapon, *i, "trigger") > 0.0)
                .expect("the air is heard all the same");
            assert_eq!(
                s.get(Family::Weapon, index, "near"),
                gulps,
                "screen {screen}, watching {watched}"
            );
        }
    }

    #[test]
    fn special_moves_and_water_are_heard() {
        let at = [6.0, 0.0, 0.0];
        for (event, other, kind) in [
            (sim_event::SPECIAL, car_special::SUNROOF, Fire::Roof),
            (sim_event::SPECIAL, car_special::COMPACTOR, Fire::Jaws),
            (sim_event::SWALLOW, 3, Fire::Swallow),
            (sim_event::CHEW, 3, Fire::Chew),
            (sim_event::CHEW, u32::MAX, Fire::Shut), // -1: nobody
            (sim_event::SPIT, 3, Fire::Spit),
            (sim_event::THROWN, 3, Fire::Thrown),
            (sim_event::BURST, 0, Fire::Burst),
            (sim_event::EXPLODE, sim_how::ROOF, Fire::Stars),
        ] {
            let (mut d, mut s) = (Director::default(), Heard::default());
            d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
            d.cue(&mut s, &with(event, 2, other as i32, 1.0, at));
            let heard = (GUNS..11).any(|i| {
                s.get(Family::Weapon, i, "kind") == kind as u32 as f32
                    && s.get(Family::Weapon, i, "trigger") > 0.0
            });
            assert!(heard, "{kind:?}");
        }
    }

    #[test]
    fn points_dont_stop_the_reels() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        d.frame(&mut s, &hud(game_screen::PLAY), 1.0);
        let pulled = with(sim_event::REELS, 3, 2, 1.8, [9.0, 0.0, 0.0]);
        d.cue(&mut s, &pulled);
        d.cue(&mut s, &with(sim_event::POINTS, 0, 1, 100.0, [0.0; 3]));
        let kind = |s: &Heard, i| s.get(Family::Interface, i, "kind");
        assert_eq!(kind(&s, MACHINE), Say::Reels as u32 as f32);
        assert_eq!(s.get(Family::Interface, MACHINE, "power"), 1.8);
        assert_eq!(kind(&s, 1), Say::Wrecked as u32 as f32);
        for (result, say) in [
            (sim_jackpot::MOON, Say::Moon),
            (sim_jackpot::SWAP, Say::Swap),
            (sim_jackpot::TURBO, Say::Turbo),
            (sim_jackpot::ARSENAL, Say::Arsenal),
            (sim_jackpot::TILT, Say::Tilt),
        ] {
            d.cue(
                &mut s,
                &with(sim_event::JACKPOT, 3, result as i32, 9.0, [0.0; 3]),
            );
            assert_eq!(kind(&s, MACHINE), say as u32 as f32);
        }
        // In a pause they stand still.
        d.cue(&mut s, &pulled);
        d.frame(&mut s, &hud(game_screen::PAUSED), 1.1);
        assert_eq!(s.get(Family::Interface, MACHINE, "gain"), 0.0);
    }

    #[test]
    fn the_road_burns_until_it_is_out() {
        let (mut d, mut s) = (Director::default(), Heard::default());
        let mut h = hud(game_screen::PLAY);
        let fire = (game_hud::SOUND + game_sound::FIRE) as usize;
        h[fire..fire + 4].copy_from_slice(&[6.0, 0.0, 9.0, 0.6]);
        d.frame(&mut s, &h, 1.0);
        let live = |s: &Heard| s.get(Family::Flight, FIRE, "live");
        assert_eq!(live(&s), 1.0);
        assert_eq!(s.places[&(Family::Flight as usize, FIRE)], [6.0, 0.0, 9.0]);
        h[fire + 3] = 0.0;
        d.frame(&mut s, &h, 1.1);
        assert_eq!(live(&s), 0.0);
    }
}
