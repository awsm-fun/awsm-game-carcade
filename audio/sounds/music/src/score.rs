//! What is played: chords, patterns and little tunes, put together anew for every match.
//!
//! All of it stays in D major without its seventh, like the chimes of the interface: they
//! may sound at any moment and always fit. A match is made of parts of eight bars. Each
//! picks its chords, its bass line, its comping and its tune from the match's own dice, and
//! no part is of the same kind as the one before. The four minutes until the last one are
//! 108 bars, and the four bars before it build up to it.

use dsp::Rng;

/// A bass note and four above it, as MIDI numbers.
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct Chord {
    pub bass: u8,
    pub notes: [u8; 4],
}
const fn chord(bass: u8, notes: [u8; 4]) -> Chord {
    Chord { bass, notes }
}

const EM9: Chord = chord(40, [55, 59, 62, 66]);
const A9: Chord = chord(33, [55, 59, 62, 64]); // with a fourth instead of a third
const D6: Chord = chord(38, [54, 57, 59, 64]);
const BM7: Chord = chord(35, [54, 57, 59, 62]);
const G9: Chord = chord(31, [54, 59, 62, 69]);
const D_F: Chord = chord(42, [54, 57, 62, 64]); // D over F sharp

const SONGS: [[Chord; 4]; 6] = [
    [G9, A9, BM7, D_F],
    [EM9, A9, D6, BM7],
    [BM7, G9, EM9, A9],
    [G9, D_F, EM9, A9],
    [EM9, G9, BM7, A9],
    [D6, BM7, G9, A9],
];

/// The bass: 1 the root, 2 an octave up, 3 the fifth, 4 the root, barely, 5 on the way to
/// the next chord.
const BASS: [[u8; 16]; 5] = [
    [1, 0, 0, 1, 0, 0, 2, 0, 0, 0, 1, 0, 0, 3, 0, 5],
    [1, 0, 4, 0, 0, 0, 0, 2, 0, 1, 0, 0, 3, 0, 2, 0],
    [1, 0, 0, 0, 0, 4, 1, 2, 0, 0, 1, 0, 0, 0, 2, 5],
    [1, 0, 2, 0, 0, 1, 0, 0, 1, 0, 2, 0, 0, 3, 0, 5],
    [1, 0, 0, 2, 0, 0, 1, 0, 4, 0, 3, 0, 0, 1, 0, 5],
];
const BASS_CALM: [[u8; 16]; 2] = [
    [1, 0, 0, 0, 0, 0, 0, 3, 0, 0, 1, 0, 0, 0, 0, 0],
    [1, 0, 0, 0, 0, 0, 4, 0, 0, 0, 2, 0, 0, 0, 3, 0],
];
const BASS_LAST: [[u8; 16]; 2] = [
    [1, 0, 2, 0, 1, 0, 2, 4, 1, 0, 2, 0, 1, 0, 2, 5],
    [1, 4, 2, 0, 1, 0, 2, 0, 1, 4, 2, 0, 3, 0, 2, 5],
];

/// Where the bass drum falls. The snare is on 4 and 12.
const KICKS: [&[usize]; 5] = [
    &[0, 10],
    &[0, 7, 10],
    &[0, 3, 10],
    &[0, 6, 10],
    &[0, 7, 10, 13],
];

/// Where the keys put a chord, and for how many steps.
const COMPS: [&[(usize, u8)]; 6] = [
    &[(2, 2), (6, 1), (10, 3)],
    &[(0, 2), (7, 3)],
    &[(3, 1), (6, 3), (14, 1)],
    &[(4, 1), (7, 1), (12, 2)],
    &[(2, 1), (3, 2), (11, 2)],
    &[(6, 2), (14, 2)],
];

/// The rhythm of a tune, over two bars: when, and for how long.
const TUNES: [&[(usize, u8)]; 6] = [
    &[(0, 3), (3, 3), (6, 5), (14, 2), (16, 6), (26, 4)],
    &[(2, 2), (4, 2), (6, 6), (16, 3), (19, 3), (22, 8)],
    &[(4, 2), (6, 2), (8, 7), (20, 4), (24, 6)],
    &[(0, 6), (8, 2), (10, 5), (16, 11)],
    &[(6, 2), (8, 2), (10, 2), (12, 9), (26, 2), (28, 4)],
    &[(0, 2), (3, 2), (6, 2), (9, 6), (18, 2), (20, 8)],
];
/// D major with five notes: what a tune is made of.
const SCALE: [u8; 7] = [66, 69, 71, 74, 76, 78, 81];

#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
#[repr(u32)]
pub enum Scene {
    #[default]
    None = 0,
    Title = 1,
    /// Before the start: everything waits.
    Wait = 2,
    Match = 3,
    Last = 4,
    Over = 5,
}

impl Scene {
    pub fn of(x: f32) -> Self {
        match x as u32 {
            1 => Scene::Title,
            2 => Scene::Wait,
            3 => Scene::Match,
            4 => Scene::Last,
            5 => Scene::Over,
            _ => Scene::None,
        }
    }
    /// Beats a minute.
    pub fn bpm(self) -> f32 {
        match self {
            Scene::Match | Scene::Wait => 108.0,
            Scene::Last => 120.0,
            _ => 92.0,
        }
    }
}

/// What kind of part it is.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub enum Part {
    #[default]
    Still,
    /// Bass, drums and keys.
    Groove,
    /// With strings, and a tune.
    Tune,
    /// Bass and drums, and now and then something from far away.
    Bare,
    /// No drum but a hat: strings and keys.
    Break,
    /// Up to the last minute.
    Build,
    /// The last minute.
    Race,
    /// The last chord.
    End,
}

/// What starts at one step, a sixteenth. Levels are 0 .. 1; 0 is nothing.
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct Step {
    pub kick: f32,
    pub snare: f32,
    pub clap: f32,
    pub hat: f32,
    pub open: f32,
    pub shaker: f32,
    /// Level, and how high: 0 .. 1.
    pub tom: (f32, f32),
    pub crash: f32,
    /// Note, level, steps.
    pub bass: Option<(u8, f32, f32)>,
    pub keys: Option<(Chord, f32, f32)>,
    /// They go on until the next one.
    pub strings: Option<(Chord, f32)>,
    pub silence_strings: bool,
    pub tune: Option<(u8, f32, f32)>,
    pub arp: Option<(u8, f32)>,
    /// 0 .. 1 on the way up to the last minute.
    pub rise: f32,
}

#[derive(Clone, Copy, Default)]
struct Dice {
    song: usize,
    slow: bool,
    bass: usize,
    kick: usize,
    comp: [usize; 2],
    rhythm: usize,
    tune: [u8; 8],
    hats: usize,
    ghosts: [bool; 16],
    seed: u32,
}

#[derive(Clone, Copy, Default)]
pub struct Score {
    scene: Scene,
    seed: u32,
    pub part: Part,
    /// Bars of this scene so far, this one included, and of this part.
    pub bar: u32,
    at: u32,
    parts: u32,
    step: usize,
    dice: Dice,
}

fn tone_of(chord: &Chord, note: u8) -> bool {
    chord.notes.iter().any(|n| n % 12 == note % 12) || chord.bass % 12 == note % 12
}

/// The nearest note of the scale that belongs to the chord.
fn fitting(chord: &Chord, note: u8) -> u8 {
    SCALE
        .into_iter()
        .filter(|n| tone_of(chord, *n))
        .min_by_key(|n| n.abs_diff(note))
        .unwrap_or(note)
}

/// The next note of D major under this one, without the seventh.
fn below(note: u8) -> u8 {
    (1..5)
        .map(|by| note - by)
        .find(|n| [2, 4, 6, 7, 9, 11].contains(&(n % 12)))
        .unwrap_or(note)
}

impl Score {
    pub fn new(scene: Scene, seed: u32) -> Self {
        Score {
            scene,
            seed,
            ..Default::default()
        }
    }
    pub fn scene(&self) -> Scene {
        self.scene
    }
    /// Sixteenths since the last bar line.
    pub fn step_of_bar(&self) -> usize {
        self.step
    }

    fn roll(&mut self) {
        let was = self.dice;
        let mut rng = Rng::new(
            self.seed
                .wrapping_mul(0x9e37)
                .wrapping_add(self.parts * 7919 + self.scene as u32 * 104_729 + 1),
        );
        for _ in 0..8 {
            rng.uni(); // the first few are alike for neighbouring seeds
        }
        // Another one than before.
        let mut pick = |n: usize, old: usize| {
            if self.parts <= 1 {
                return (rng.uni() * n as f32) as usize;
            }
            let i = (rng.uni() * (n - 1) as f32) as usize;
            if i >= old {
                i + 1
            } else {
                i
            }
        };
        let mut dice = Dice {
            song: pick(SONGS.len(), was.song),
            bass: pick(BASS.len(), was.bass),
            kick: pick(KICKS.len(), was.kick),
            comp: [
                pick(COMPS.len(), was.comp[0]),
                pick(COMPS.len(), was.comp[1]),
            ],
            rhythm: pick(TUNES.len(), was.rhythm),
            hats: pick(4, was.hats),
            ..was
        };
        dice.slow = rng.uni() < 0.3;
        for (i, ghost) in dice.ghosts.iter_mut().enumerate() {
            *ghost = [6, 7, 9, 14, 15].contains(&i) && rng.uni() < 0.35;
        }
        // A walk over the scale: mostly steps, now and then a leap, and back again.
        let mut at = 2.0 + 2.0 * rng.uni();
        for note in dice.tune.iter_mut() {
            *note = SCALE[at as usize];
            let leap = if rng.uni() < 0.25 { 2.0 } else { 1.0 };
            let up = rng.uni() < if at > 3.5 { 0.35 } else { 0.65 };
            at = (at + if up { leap } else { -leap }).clamp(0.0, 6.0);
        }
        dice.seed = (rng.uni() * 1.0e6) as u32;
        self.dice = dice;
    }

    /// At a bar line. `left`: whole bars until this scene is over, with the one that begins
    /// now, if anybody knows.
    fn bar(&mut self, left: Option<u32>) {
        self.bar += 1;
        self.at += 1;
        let first = self.bar == 1;
        let part = match (self.scene, left) {
            (Scene::None, _) => Part::Still,
            (Scene::Wait, _) => Part::Break,
            (Scene::Over, _) if self.bar <= 3 => Part::End,
            (Scene::Match, Some(1..=4)) => Part::Build,
            // The last minute is due, if the clock is a moment behind.
            (Scene::Match, Some(0)) => Part::Still,
            _ if !first && self.at < 8 && self.part != Part::End => return,
            (Scene::Last, _) => Part::Race,
            (Scene::Title | Scene::Over, _) => match self.parts % 4 {
                0 => Part::Break,
                1 | 3 => Part::Tune,
                _ => Part::Groove,
            },
            (Scene::Match, _) => {
                // It starts with what drives, and never plays the same kind twice.
                let mut rng = Rng::new(self.seed ^ (self.parts * 31 + 7));
                for _ in 0..8 {
                    rng.uni();
                }
                let kinds = [Part::Groove, Part::Tune, Part::Bare, Part::Break];
                let old = kinds.iter().position(|k| *k == self.part);
                match old {
                    None => Part::Groove,
                    Some(old) => {
                        // A break is good now and then, not often.
                        let many = if self.parts % 4 == 3 { 4 } else { 3 };
                        let step = 1 + (rng.uni() * (many - 1) as f32) as usize;
                        kinds[(old.min(many - 1) + step) % many]
                    }
                }
            }
        };
        let starts = part != self.part || self.at >= 8 || first;
        self.part = part;
        if starts {
            self.at = 0;
            self.parts += 1;
            self.roll();
        }
    }

    fn chord(&self, later: u32) -> Chord {
        if self.part == Part::End {
            return D6;
        }
        let at = self.at + later;
        let song = &SONGS[self.dice.song];
        song[if self.dice.slow { at / 2 } else { at } as usize % 4]
    }

    /// The next step.
    pub fn next(&mut self, left: Option<u32>) -> Step {
        let i = self.step;
        if i == 0 {
            self.bar(left);
        }
        self.step = (self.step + 1) % 16;
        let step = self.play(i);
        if self.scene == Scene::None {
            Step::default()
        } else {
            step
        }
    }

    fn play(&self, i: usize) -> Step {
        let d = &self.dice;
        let here = self.chord(0);
        let mut out = Step::default();
        // The same dice for the same step.
        let mut rng = Rng::new(d.seed + self.at * 16 + i as u32);
        rng.uni();
        rng.uni();
        let calm = matches!(self.scene, Scene::Title | Scene::Over);
        let race = self.part == Part::Race;
        let drums = !matches!(self.part, Part::Break | Part::End | Part::Still);
        let new_chord = i == 0 && (self.at == 0 || self.chord(0) != before(self));
        let last_bar = self.at == 7;

        match self.part {
            Part::Still => return out,
            Part::End => {
                if self.bar == 1 && i == 0 {
                    out.crash = 0.8;
                    out.kick = 1.0;
                    out.bass = Some((D6.bass, 0.9, 14.0));
                    out.keys = Some((D6, 0.9, 16.0));
                    out.strings = Some((D6, 0.7));
                }
                return out;
            }
            Part::Build => {
                let up = (self.at as f32 + i as f32 / 16.0) / 4.0;
                out.rise = 0.05 + 0.95 * up;
                // The snare: quarters, eighths, sixteenths.
                let every = [4, 4, 2, 1][self.at.min(3) as usize];
                if i.is_multiple_of(every) {
                    out.snare = 0.2 + 0.55 * up;
                }
                // Nothing at all just before it.
                if self.at == 3 && i >= 14 {
                    return Step {
                        rise: 0.0,
                        silence_strings: true,
                        ..Default::default()
                    };
                }
                if i.is_multiple_of(8) && self.at < 3 {
                    out.kick = 0.8;
                }
                if i.is_multiple_of(2) {
                    out.bass = Some((A9.bass, 0.4 + 0.4 * up, 1.0));
                }
                if i == 0 {
                    out.strings = Some((if self.at < 2 { G9 } else { A9 }, 0.5 + 0.5 * up));
                }
                return out;
            }
            _ => {}
        }

        // ── Drums ──
        if drums {
            let fill = last_bar && i >= 12 && !calm;
            if race {
                if i.is_multiple_of(4) {
                    out.kick = 1.0;
                }
                out.clap = if i == 4 || i == 12 { 0.9 } else { 0.0 };
                out.open = if i % 4 == 2 { 0.6 } else { 0.0 };
                out.shaker = if i % 2 == 1 { 0.5 } else { 0.3 };
            } else {
                if KICKS[d.kick].contains(&i) {
                    out.kick = if i == 0 { 1.0 } else { 0.8 };
                }
                let soft = if calm { 0.75 } else { 1.0 };
                out.kick *= soft;
                out.hat = match d.hats {
                    0 if i.is_multiple_of(2) => 0.6,
                    1 => [0.7, 0.25, 0.45, 0.3][i % 4],
                    2 if i % 4 != 1 => [0.4, 0.0, 0.7, 0.25][i % 4],
                    3 if i % 4 == 2 || i % 8 == 7 => 0.7,
                    _ => 0.0,
                } * soft;
                if d.hats != 3 && i == 14 && self.at % 2 == 1 {
                    out.open = 0.45 * soft;
                    out.hat = 0.0;
                }
            }
            if i == 4 || i == 12 {
                out.snare = if calm { 0.6 } else { 0.9 };
            } else if d.ghosts[i] && !fill {
                out.snare = 0.14;
            }
            if fill && rng.uni() < 0.8 {
                out.tom = (0.7, 1.0 - (i - 12) as f32 / 4.0);
                out.snare = 0.0;
            }
            if self.at == 0 && i == 0 && !calm && (self.bar == 1 || rng.uni() < 0.6) {
                out.crash = if self.bar == 1 { 0.9 } else { 0.45 };
            }
        } else if i % 4 == 2 && self.scene != Scene::Title {
            out.hat = 0.35;
        }

        // ── Bass ──
        let line = if race {
            &BASS_LAST[d.bass % 2]
        } else if calm {
            &BASS_CALM[d.bass % 2]
        } else {
            &BASS[d.bass]
        };
        if self.part != Part::Break {
            let next = self.chord(1);
            let (note, level, long) = match line[i] {
                1 => (here.bass, 0.9, 2.2),
                2 => (here.bass + 12, 0.75, 1.0),
                3 => (here.bass + 7, 0.75, 1.5),
                4 => (here.bass, 0.35, 0.5),
                5 => (below(next.bass), 0.7, 0.9),
                _ => (0, 0.0, 0.0),
            };
            // The fifth over F sharp is the seventh we do without.
            let note = if note % 12 == 1 { here.bass + 12 } else { note };
            if level > 0.0 {
                let long = if calm { long * 1.8 } else { long };
                out.bass = Some((note, level, long));
            }
        } else if new_chord && self.scene != Scene::Wait {
            out.bass = Some((here.bass, 0.6, 12.0));
        }

        // ── Keys ──
        if !matches!(self.part, Part::Bare) || self.at % 4 == 3 {
            let comp = COMPS[d.comp[(self.at % 2) as usize]];
            if let Some((_, long)) = comp.iter().find(|(at, _)| *at == i) {
                let level = 0.55 + 0.25 * rng.uni();
                out.keys = Some((here, level, *long as f32));
            }
        }

        // ── Strings ──
        if matches!(self.part, Part::Tune | Part::Break | Part::Race) {
            if new_chord {
                out.strings = Some((here, if self.part == Part::Break { 0.9 } else { 0.65 }));
            }
        } else if i == 0 && self.at == 0 {
            out.silence_strings = true;
        }

        // ── The tune ──
        let sings = self.part == Part::Tune || (race && d.song.is_multiple_of(2));
        if sings {
            out.tune = self.tune(i, &here);
        } else if self.part == Part::Bare && self.at % 4 == 1 && i == 6 {
            out.tune = Some((fitting(&here, d.tune[0]), 0.5, 5.0));
        }

        // ── Sparks ──
        if race || (self.part == Part::Groove && self.at >= 4 && d.comp[0].is_multiple_of(2)) {
            let order = [0, 2, 1, 3, 2, 0, 3, 1];
            if i.is_multiple_of(2) || race {
                let n = order[(i + d.rhythm) % 8];
                let up = if (i + self.at as usize).is_multiple_of(3) {
                    24
                } else {
                    12
                };
                let level = if race { 0.7 } else { 0.4 };
                out.arp = Some((here.notes[n] + up, level * (0.6 + 0.4 * rng.uni())));
            }
        }
        out
    }

    /// Two bars, the same once more a little differently, the two again, and an end.
    fn tune(&self, i: usize, here: &Chord) -> Option<(u8, f32, f32)> {
        let d = &self.dice;
        let rhythm = TUNES[d.rhythm];
        let at = (self.at % 2) as usize * 16 + i;
        let n = rhythm.iter().position(|(when, _)| *when == at)?;
        let ends = self.at >= 6;
        if ends && n > 2 {
            return (n == 3).then(|| (fitting(here, 74), 0.85, 10.0));
        }
        let mut note = d.tune[n];
        if (2..4).contains(&self.at) && n + 2 >= rhythm.len() {
            note = d.tune[n + 2];
        }
        let long = rhythm[n].1;
        // What lasts, and what is on the beat, belongs to the chord.
        if long >= 4 || at.is_multiple_of(4) {
            note = fitting(here, note);
        }
        let level = if at.is_multiple_of(8) { 0.9 } else { 0.72 };
        Some((note, level, long as f32 * 0.92))
    }
}

/// The chord of the bar before this one.
fn before(score: &Score) -> Chord {
    let mut old = *score;
    old.at = old.at.saturating_sub(1);
    old.chord(0)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// All steps of a match, and which part each belongs to: 108 bars, and the last 30.
    fn a_match(seed: u32) -> Vec<(Part, Step)> {
        let mut steps = Vec::new();
        for (scene, bars) in [(Scene::Match, 108), (Scene::Last, 30)] {
            let mut score = Score::new(scene, seed);
            for bar in 0..bars {
                for _ in 0..16 {
                    let step = score.next(Some(bars - bar));
                    steps.push((score.part, step));
                }
            }
        }
        steps
    }

    fn notes(step: &Step) -> Vec<u8> {
        let chords = step.keys.map(|k| k.0).into_iter();
        let mut all: Vec<u8> = chords
            .chain(step.strings.map(|s| s.0))
            .flat_map(|c| [c.notes[0], c.notes[1], c.notes[2], c.notes[3], c.bass])
            .collect();
        all.extend(step.bass.map(|b| b.0));
        all.extend(step.tune.map(|t| t.0));
        all.extend(step.arp.map(|a| a.0));
        all
    }

    #[test]
    fn every_note_goes_with_the_chimes() {
        // D major without its seventh: the interface may chime at any moment.
        for seed in 0..40 {
            for (_, step) in a_match(seed) {
                for note in notes(&step) {
                    assert!([2, 4, 6, 7, 9, 11].contains(&(note % 12)), "{seed}: {note}");
                }
            }
        }
    }

    #[test]
    fn no_eight_bars_are_like_others_in_the_same_match() {
        for seed in 0..40 {
            let steps = a_match(seed);
            let parts: Vec<_> = steps.chunks(8 * 16).collect();
            for (a, one) in parts.iter().enumerate() {
                for (b, other) in parts.iter().enumerate().take(a) {
                    assert!(one != other, "{seed}: {a} and {b}");
                }
            }
        }
    }

    #[test]
    fn the_tenth_match_is_another_one_and_the_same_dice_play_the_same() {
        assert!(a_match(7) == a_match(7));
        let starts: Vec<_> = (0..10)
            .map(|seed| a_match(seed)[..8 * 16].to_vec())
            .collect();
        for a in 0..10 {
            for b in 0..a {
                assert!(starts[a] != starts[b], "{a} and {b}");
            }
        }
    }

    #[test]
    fn it_builds_up_to_the_last_minute_and_rests_now_and_then() {
        for seed in 0..40 {
            let steps = a_match(seed);
            let part = |bar: usize| steps[bar * 16].0;
            assert!(matches!(part(0), Part::Groove), "{seed}");
            for bar in 0..108 {
                assert_eq!(part(bar) == Part::Build, bar >= 104, "{seed}: bar {bar}");
            }
            assert!((108..138).all(|bar| part(bar) == Part::Race), "{seed}");
            // The tune isn't always there: that would wear out first.
            let bars = |kind| (0..108).filter(|bar| part(*bar) == kind).count();
            let (tune, drums) = (bars(Part::Tune), 108 - bars(Part::Break));
            assert!((16..=56).contains(&tune), "{seed}: {tune} bars of tune");
            assert!(drums > 70, "{seed}: {drums}");
        }
    }

    #[test]
    fn a_match_without_an_end_goes_on() {
        let mut score = Score::new(Scene::Match, 3);
        for _ in 0..16 * 400 {
            score.next(None);
            assert!(!matches!(score.part, Part::Build | Part::Still));
        }
    }
}
