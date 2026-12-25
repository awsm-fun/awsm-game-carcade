//! The tram: forty tons that come through the middle of the street and don't brake.
//!
//! **What makes the energy:** steel wheels on steel rails, and a motor that turns with them.
//! * **bell:** at the gate it comes through, twice a second, as the lamps blink. It rings
//!   from the moment the tram is announced until it is there.
//! * **rails:** they carry what rolls on them far ahead. They begin to sing while the tram
//!   is still away, thin and high, and more and more.
//! * **horn:** three notes at once, when it comes in.
//! * **rolls:** the roar of the wheels, the rumble of the floor, and the motor's whine, which
//!   is what drops when it has passed. Its four axles hit every joint of the rails:
//!   ta-tam, and ta-tam.
//!
//! Bell and horn don't wait for something to begin: they follow how long the tram is in, so
//! that after a pause they are where they would be anyway.
//!
//! Aims at a gain of 1: a stroke of the bell peaks at -6 dB and is 20 dB down in 0.3 s. The
//! horn is at -14 dB rms, the rails end at -36, and rolling at 24 m/s is at -21 with its
//! joints 8 dB over that.

use dsp::*;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

const BELL: [Mode; 6] = [
    (742.0, 0.75, 0.8),
    (1121.0, 0.55, 0.5),
    (1809.0, 0.42, 0.55),
    (2467.0, 0.30, 0.35),
    (3522.0, 0.20, 0.25),
    (4810.0, 0.12, 0.14),
];
const JOINT: [Mode; 6] = [
    (86.0, 0.10, 0.9),
    (161.0, 0.08, 0.6),
    (612.0, 0.06, 0.4),
    (1180.0, 0.07, 0.42),
    (2070.0, 0.06, 0.32),
    (3390.0, 0.04, 0.2),
];
/// Hz, and how loud: what a rail sings.
const SONG: [(f32, f32); 3] = [(2630.0, 1.0), (3870.0, 0.7), (5710.0, 0.45)];
/// A dark chord, far under the cars' horns and rougher.
const HORN: [f32; 3] = [277.2, 329.6, 415.3];
/// Behind its front, m.
const AXLES: [f32; 4] = [2.6, 4.5, 19.5, 21.4];
/// A rail is so long, m.
const RAIL: f32 = 15.0;
/// Seconds from one stroke of the bell to the next, as the lamps blink.
const STROKE: f32 = 0.5;

#[repr(usize)]
enum P {
    Bell,
    Comes,
    Rolls,
    Into,
    Still,
    Doppler,
    Air,
    Gain,
}

pub struct Tram {
    sr: f32,
    rng: Rng,
    stills: f32,
    left: f32, // seconds of what still rings
    bell: Modes<6>,
    stroke: Blow,
    beat: Option<f32>, // which half second it last rang for
    joint: Modes<6>,
    clack: Blow,
    way: f32,
    axle: usize,
    song: [[Svf; 3]; 2],
    singing: f32,
    roar: [[Svf; 2]; 2],
    floor: [Svf; 2],
    whine: [f32; 2],
    speed: f32, // the last one it had
    here: f32,  // 0 .. 1: how much of it is in
    into: f32,  // seconds since its front came in, below 0 until it does
    horn: [f32; 3],
    blows: f32, // how much of the horn is heard
    throat: [Svf; 2],
    out: Out,
}

impl Processor for Tram {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("bell", 0.0, 1.0, 0.0),   // 1 while it rings
        ParamDesc::new("comes", 0.0, 1.0, 0.0),  // 0 far, 1 here: what the rails know
        ParamDesc::new("rolls", 0.0, 60.0, 0.0), // m/s, once it is in
        // Seconds since its front came in, below 0 until it does.
        ParamDesc::new("into", -100.0, 1.0e6, GONE),
        ParamDesc::new("still", 0.0, 1.0e6, 0.0), // what rings is over: a pause, another match
        ParamDesc::new("doppler", 0.5, 2.0, 1.0),
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        let mut tram = Tram {
            sr,
            rng: Rng::new(0x72a3),
            stills: 0.0,
            left: 0.0,
            bell: Modes::default(),
            stroke: Blow::default(),
            beat: None,
            joint: Modes::default(),
            clack: Blow::default(),
            way: 0.0,
            axle: 0,
            song: Default::default(),
            singing: 0.0,
            roar: Default::default(),
            floor: Default::default(),
            whine: [0.0; 2],
            speed: 0.0,
            here: 0.0,
            into: GONE,
            horn: [0.0; 3],
            blows: 0.0,
            throat: Default::default(),
            out: Out::default(),
        };
        for (i, (hz, t, g)) in BELL.into_iter().enumerate() {
            tram.bell.set(i, hz, t, g, sr);
        }
        tram
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        let ends = p(P::Still) != self.stills;
        self.stills = p(P::Still);
        let (rings, comes, rolls) = (p(P::Bell) > 0.5, p(P::Comes), p(P::Rolls));
        let there = rings || comes > 0.0 || rolls > 0.0;
        if there {
            if self.left <= 0.0 {
                self.out.jump();
            }
            self.left = 1.5;
            // It hears of the time once a frame, and counts on by itself in between.
            if (p(P::Into) - self.into).abs() > ASTRAY {
                self.into = p(P::Into);
                self.beat = None;
            }
        } else {
            self.into = GONE;
        }
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        self.left -= frames as f32 / sr;
        // It doesn't brake when it is gone.
        if rolls > 0.0 {
            self.speed = rolls;
        }
        let gain = if ends { 0.0 } else { p(P::Gain) };
        self.out.set(p(P::Air), gain * LOUD, frames, sr);
        let doppler = p(P::Doppler);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            let n = left.len();
            let dt = n as f32 / sr;
            self.into += dt;
            if there {
                // The game's time can stand still, when the page hangs or a player's line does.
                self.into = self.into.min(p(P::Into) + AHEAD);
            }
            self.ring(rings);
            let here = if rolls > 0.0 { 1.0 } else { 0.0 };
            self.here += toward(0.22, n, sr) * (here - self.here);
            if here == 0.0 && self.here < 1.0e-4 {
                self.here = 0.0;
            }
            let fast = self.speed / 24.0 * self.here;
            self.clatter(fast, dt);
            // They are heard while it is still away; then the roar is louder.
            let sings = comes * comes * comes * (0.55 + 0.45 * self.rng.uni());
            self.singing += toward(0.05, n, sr) * (sings - self.singing);
            self.singing = settle(self.singing);
            let song_k = SONG.map(|(hz, _)| SvfK::new(hz * doppler.min(1.1), 26.0, sr));
            let roar_k = [
                SvfK::new(730.0 * doppler, 0.9, sr),
                SvfK::new(1750.0 * doppler, 0.8, sr),
            ];
            let floor_k = SvfK::new(71.0 * doppler, 0.9, sr);
            let whine = [23.5, 58.0].map(|per| per * self.speed * doppler / sr);
            let horn = smooth(self.into, 0.0, 0.05) * smooth(HORN_LASTS - self.into, 0.0, 0.16);
            // In the middle of it, after a pause, it may not click.
            self.blows = settle(self.blows + toward(0.01, n, sr) * (horn - self.blows));
            let horn = self.blows;
            let throat_k = SvfK::new(1250.0, 0.7, sr);
            for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                let noise = [self.rng.bi(), self.rng.bi()];
                let mut y = 0.9 * self.bell.push(self.stroke.step());
                y += self.joint.push(self.clack.step());
                let mut ears = [0.0; 2];
                if self.singing > 0.0 {
                    for (e, ear) in ears.iter_mut().enumerate() {
                        for (i, (_, loud)) in SONG.iter().enumerate() {
                            let s = self.song[e][i].run(noise[e], &song_k[i]).band;
                            *ear += 0.36 * self.singing * loud * s;
                        }
                    }
                }
                if fast > 0.0 {
                    let deep = self.floor[0].run(noise[0], &floor_k).low;
                    let deep = self.floor[1].run(deep, &floor_k).low;
                    for (e, ear) in ears.iter_mut().enumerate() {
                        let a = self.roar[e][0].run(noise[e], &roar_k[0]).band;
                        let b = self.roar[e][1].run(noise[e], &roar_k[1]).band;
                        *ear += fast * fast * (0.20 * a + 0.13 * b + 1.5 * deep);
                    }
                    turn(&mut self.whine[0], whine[0]);
                    turn(&mut self.whine[1], whine[1]);
                    y += fast * (0.050 * sin1(self.whine[0]) + 0.022 * sin1(self.whine[1]));
                }
                if horn > 0.0 {
                    let mut chord = 0.0;
                    for (phase, hz) in self.horn.iter_mut().zip(HORN) {
                        turn(phase, hz * doppler / sr);
                        // A reed that opens for a third of the time.
                        chord += soft(3.0 * (sin1(*phase) - 0.45));
                    }
                    let first = self.throat[0].run(chord, &throat_k).low;
                    y += 0.16 * horn * self.throat[1].run(first, &throat_k).low;
                }
                let (a, b) = self.out.run(y + ears[0], y + ears[1]);
                *l = a;
                *r = b;
            }
        }
        if ends {
            *self = Tram {
                rng: self.rng,
                stills: self.stills,
                ..Tram::new(sr)
            };
        }
    }
}

impl Tram {
    /// On the half seconds before it comes in: then the lamps light up.
    fn ring(&mut self, rings: bool) {
        if !rings {
            self.beat = None;
            return;
        }
        let beat = (self.into / STROKE).floor();
        // Who comes back between two strokes waits for the next.
        let on_time = self.beat.is_some() || self.into - beat * STROKE < 0.06;
        if self.beat != Some(beat) && on_time {
            self.stroke = Blow::new(0.0003, self.rng.range(0.36, 0.42), self.sr);
        }
        self.beat = Some(beat);
    }

    /// Each axle over each joint.
    fn clatter(&mut self, fast: f32, dt: f32) {
        if fast <= 0.05 {
            return;
        }
        self.way += self.speed * dt;
        let next = AXLES[self.axle];
        if self.way < next {
            return;
        }
        self.axle += 1;
        if self.axle == AXLES.len() {
            // They are longer than a rail apart, but it is always the same rhythm.
            self.axle = 0;
            self.way -= RAIL * 1.5;
        }
        for (i, (hz, t, g)) in JOINT.into_iter().enumerate() {
            let g = g * self.rng.range(0.7, 1.1);
            self.joint
                .set(i, hz * self.rng.vary(1.0, 0.02), t, g, self.sr);
        }
        let force = 0.36 * fast * self.rng.range(0.8, 1.0);
        self.clack = Blow::new(0.0011, force, self.sr);
    }
}

const HORN_LASTS: f32 = 1.1;
/// So far it counts on by itself, seconds: two or three slow frames.
const AHEAD: f32 = 0.08;
/// And with so much between them the game's time has jumped.
const ASTRAY: f32 = 0.12;
/// It has been in for so long that nothing of it is news.
const GONE: f32 = 1000.0;
const LOUD: f32 = 0.9;

dsp::worklet!(Tram);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run, Stereo, SR};

    fn at(name: &str) -> usize {
        param::<Tram>(name)
    }
    fn part(s: &Stereo, from: f32, to: f32) -> &[[f32; 2]] {
        &s[(from * SR) as usize..(to * SR) as usize]
    }

    #[test]
    fn the_bell_rings_twice_a_second_and_then_not_any_more() {
        let s = run::<Tram>(6.0, |t, v| {
            v[at("bell")] = f32::from(t < 3.95);
            v[at("into")] = t - 4.0;
        });
        let loud = |i: usize| report(&s[i * 480..(i + 1) * 480]).peak;
        let strokes = (1..599).filter(|i| loud(*i) > loud(i - 1) + 6.0).count();
        assert_eq!(strokes, 7, "after the first");
        assert_eq!(s[s.len() - 1], [0.0; 2]);
    }

    #[test]
    fn the_rails_know_of_it_first() {
        let s = run::<Tram>(4.0, |t, v| v[at("comes")] = 0.25 * t);
        let [early, late] = [part(&s, 1.5, 2.0), part(&s, 3.5, 4.0)].map(report);
        assert!(late.rms > early.rms + 10.0, "{} {}", early.rms, late.rms);
        assert!(late.centre > 2000.0 && late.rms < -30.0);
    }

    #[test]
    fn the_horn_sounds_once_when_it_comes_in() {
        let s = run::<Tram>(4.0, |t, v| {
            // A step back in the match: for a moment it wasn't in yet.
            let back = if t < 2.0 { 0.0 } else { 0.03 };
            v[at("into")] = t - back;
            v[at("rolls")] = if t < 2.0 || t > 2.02 { 24.0 } else { 0.0 };
        });
        let [horn, after, again] = [(0.3, 0.9), (1.4, 1.9), (2.3, 2.9)].map(|(a, b)| {
            let r = report(part(&s, a, b));
            r.bands[2] + r.rms
        });
        assert!(horn > after + 5.0, "{horn} {after}");
        assert!((after - again).abs() < 3.0, "{after} {again}");
    }

    #[test]
    fn after_a_pause_bell_and_horn_are_where_they_were() {
        // Still for a second, `into` seconds after its front came in.
        let pause = |into: f32| {
            run::<Tram>(3.0, |t, v| {
                let now = into - 1.0 + if t < 1.0 { t } else { (t - 1.0).max(1.0) };
                let on = !(1.0..2.0).contains(&t);
                v[at("still")] = f32::from(t >= 1.0);
                v[at("into")] = now;
                v[at("bell")] = f32::from(on && now < 0.0);
                v[at("rolls")] = if on && now >= 0.0 { 24.0 } else { 0.0 };
            })
        };
        let blows = |s: &Stereo, from: f32| {
            let r = report(part(s, from, from + 0.3));
            r.bands[2] + r.rms
        };
        let late = pause(3.0);
        assert!((blows(&late, 2.2) - blows(&late, 0.5)).abs() < 3.0);
        // In the middle of the horn it goes on, and ends when it would have.
        let early = pause(0.4);
        assert!(blows(&early, 2.1) > blows(&early, 2.69) + 5.0);
        // 1.8 s before it comes in: the next stroke is in 0.3 s and not now.
        let rings = pause(-1.8);
        assert!(report(part(&rings, 2.0, 2.28)).peak < -60.0);
        assert!(report(part(&rings, 2.28, 2.4)).peak > -20.0);
    }

    #[test]
    fn when_the_games_time_stands_still_nothing_starts_again() {
        // From 1 s to 3 s on it stands still, `into` seconds after its front came in.
        let waits = |into: f32| {
            run::<Tram>(4.5, |t, v| {
                let now = into - 1.0 + t.min(1.0) + (t - 3.0).max(0.0);
                v[at("into")] = now;
                v[at("bell")] = f32::from(now < 0.0);
                v[at("rolls")] = if now >= 0.0 { 24.0 } else { 0.0 };
            })
        };
        // Just after a stroke of the bell: it rings out, and the next one comes in time.
        let bell = waits(-0.98);
        let peak = |from: f32| report(part(&bell, from, from + 0.4)).peak;
        assert!(peak(0.95) > peak(1.6) + 6.0, "{} {}", peak(0.95), peak(1.6));
        assert!(peak(1.6) > peak(2.5) + 3.0, "{} {}", peak(1.6), peak(2.5));
        assert!(peak(3.4) > peak(2.5) + 12.0, "{} {}", peak(3.4), peak(2.5));
        // While the horn rises: it goes on and doesn't stutter.
        let horn = waits(0.02);
        let loud = |i: usize| {
            let from = 1.5 + 0.03 * i as f32;
            report(part(&horn, from, from + 0.03)).rms
        };
        let (least, most) = (0..40)
            .map(loud)
            .fold((0.0f32, -99.0f32), |(a, b), x| (a.min(x), b.max(x)));
        assert!(most - least < 4.0, "{least} {most}");
    }

    #[test]
    fn it_can_be_told_to_be_still() {
        let s = run::<Tram>(1.0, |t, v| {
            v[at("bell")] = f32::from(t < 0.3);
            v[at("still")] = f32::from(t >= 0.3);
        });
        assert!(report(part(&s, 0.0, 0.3)).peak > -20.0);
        assert!(part(&s, 0.31, 0.99).iter().all(|x| *x == [0.0; 2]));
    }
}
