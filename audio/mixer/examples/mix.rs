//! A whole match into a file: the game's own mixer, fed with a recorded match instead of a
//! running one. `task audio:mix` records a match first and then runs this.
//!
//!     mix <recording> <folder> <first second> <seconds>
//!
//! It writes the mix, its loudest ten seconds and each family by itself, and says how loud
//! they are and what all of it costs.

use dsp::measure::{db, heading, save, Stereo, SR};
use mixer::layout::{game_hud, game_screen};
use mixer::mixer::{message, Mixer, BLOCK};
use mixer::voices::{Family, FAMILIES};
use std::time::Instant;

struct Recording {
    words: usize,
    data: Vec<f32>,
    at: usize,
}

impl Recording {
    /// The next frame's messages, as dom/audio.js would send them.
    fn next(&mut self) -> Option<(Vec<f32>, Vec<Vec<f32>>)> {
        let mut take = |count: usize| {
            self.at += count;
            self.data.get(self.at - count..self.at)
        };
        let mut hud = vec![message::FRAME as f32];
        hud.extend(take(self.words)?);
        let mut cues = Vec::new();
        for _ in 0..take(1)?[0] as usize {
            let mut cue = vec![message::CUE as f32];
            cue.extend(take(11)?);
            cues.push(cue);
        }
        Some((hud, cues))
    }
}

/// What a meter for broadcasts says (ITU-R BS.1770), without its gate.
fn lufs(s: &[[f32; 2]]) -> f32 {
    let stages = [
        (
            [1.535_124_9f64, -2.691_696_2, 1.198_392_8],
            [-1.690_659_3f64, 0.732_480_8],
        ),
        ([1.0, -2.0, 1.0], [-1.990_047_5, 0.990_072_25]),
    ];
    let mut sum = 0.0;
    for side in 0..2 {
        let mut x: Vec<f64> = s.iter().map(|v| v[side] as f64).collect();
        for (b, a) in stages {
            let (mut z1, mut z2) = (0.0, 0.0);
            for v in x.iter_mut() {
                let y = b[0] * *v + z1;
                z1 = b[1] * *v - a[0] * y + z2;
                z2 = b[2] * *v - a[1] * y;
                *v = y;
            }
        }
        sum += x.iter().map(|v| v * v).sum::<f64>() / x.len().max(1) as f64;
    }
    (-0.691 + 10.0 * sum.max(1e-12).log10()) as f32
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let [_, file, folder, first, seconds] = &args[..] else {
        panic!("mix <recording> <folder> <first second> <seconds>");
    };
    let first: usize = first.parse().expect("the first second");
    let seconds: usize = seconds.parse().expect("how many seconds");
    let bytes = std::fs::read(file).expect("the recording");
    let data: Vec<f32> = bytes
        .as_chunks::<4>()
        .0
        .iter()
        .map(|b| f32::from_le_bytes(*b))
        .collect();
    let mut recording = Recording {
        words: data[0] as usize,
        data,
        at: 1,
    };

    let mut mixer = Mixer::new(SR);
    let skip = first * SR as usize;
    let end = skip + seconds * SR as usize;
    let (mut mix, mut raw): (Stereo, Stereo) = (Vec::new(), Vec::new());
    let mut stems: Vec<Stereo> = vec![Vec::new(); FAMILIES.len()];
    // My own car's part of the first two.
    let mut mine: Vec<Stereo> = vec![Vec::new(); 2];
    let mut blocks: Vec<f64> = Vec::new();
    let (mut done, mut frame) = (0usize, 0usize);
    let none = [[0.0f32; BLOCK]; 2];

    while let Some((mut hud, cues)) = recording.next() {
        // Somebody has to be driving: the recording's car is one of the bots.
        hud[1 + game_hud::SCREEN as usize] = game_screen::PLAY as f32;
        frame += 1;
        let mut begin = Instant::now();
        mixer.tell(&hud);
        for cue in &cues {
            mixer.tell(cue);
        }
        while done < frame * SR as usize / 60 && done < end {
            let (mut l, mut r) = ([0.0f32; BLOCK], [0.0f32; BLOCK]);
            let mut parts: Vec<(Family, usize, [[f32; BLOCK]; 2])> = Vec::with_capacity(64);
            mixer.run(&none, &mut l, &mut r, |family, index, out| {
                parts.push((family, index, *out))
            });
            let took = begin.elapsed().as_secs_f64();
            begin = Instant::now();
            done += BLOCK;
            if done <= skip {
                continue;
            }
            blocks.push(took);
            let mut sum = [[0.0f32; 2]; BLOCK];
            let mut families = [[[0.0f32; 2]; BLOCK]; FAMILIES.len()];
            for (family, index, out) in &parts {
                let f = *family as usize;
                for i in 0..BLOCK {
                    for side in 0..2 {
                        sum[i][side] += out[side][i];
                        families[f][i][side] += out[side][i];
                    }
                }
                if f < mine.len() && *index == mixer.director().watched() {
                    mine[f].extend((0..BLOCK).map(|i| [out[0][i], out[1][i]]));
                }
            }
            for (stem, family) in stems.iter_mut().zip(families) {
                stem.extend(family);
            }
            raw.extend(sum);
            mix.extend(l.iter().zip(&r).map(|(a, b)| [*a, *b]));
            begin = Instant::now();
        }
        if done >= end {
            break;
        }
    }

    // The loudest ten seconds, by what goes into the limiter.
    let power: Vec<f32> = raw
        .chunks(4800)
        .map(|c| c.iter().map(|x| x[0] * x[0] + x[1] * x[1]).sum())
        .collect();
    let span = 100.min(power.len());
    let sum = |from: usize| power[from..from + span].iter().sum::<f32>();
    let from = (0..=power.len() - span)
        .max_by(|a, b| sum(*a).total_cmp(&sum(*b)))
        .unwrap_or(0);
    let busiest = from * 4800..((from + span) * 4800).min(raw.len());
    heading();
    save(folder, "mix", &mix);
    save(folder, "mix-busiest", &mix[busiest.clone()]);
    println!(
        "\nthe mix: {:.1} LUFS; its busiest ten seconds (from {:.1} s): {:.1} LUFS",
        lufs(&mix),
        from as f32 / 10.0,
        lufs(&mix[busiest.clone()])
    );
    let peak = |s: &[[f32; 2]]| {
        s.iter()
            .fold(0.0f32, |m, x| m.max(x[0].abs()).max(x[1].abs()))
    };
    println!(
        "before the limiter it peaks at {:+.1} dBFS, after it at {:+.1}\n",
        db(peak(&raw)),
        db(peak(&mix))
    );
    println!("{:<12} {:>8} {:>10} {:>8}", "", "LUFS", "busiest", "peak");
    let line = |name: &str, s: &Stereo| {
        let (all, busy) = (lufs(s), lufs(&s[busiest.clone()]));
        println!("{name:<12} {all:>8.1} {busy:>10.1} {:>8.1}", db(peak(s)));
    };
    for (spec, stem) in FAMILIES.iter().zip(&stems) {
        save_quietly(folder, spec.name, stem);
        line(spec.name, stem);
    }
    line("my engine", &mine[0]);
    line("my road", &mine[1]);
    let cost = blocks.iter().sum::<f64>() * SR as f64 / raw.len() as f64;
    blocks.sort_by(f64::total_cmp);
    println!(
        "\nall of it: {:.1}% of a core here; a block of 2667 us takes {:.0} us, one in a hundred over {:.0}",
        100.0 * cost,
        1.0e6 * blocks[blocks.len() / 2],
        1.0e6 * blocks[blocks.len() * 99 / 100]
    );
}

/// A family by itself, without a line about it.
fn save_quietly(folder: &str, name: &str, s: &[[f32; 2]]) {
    let mut bytes = Vec::with_capacity(s.len() * 4);
    for x in s.iter().flatten() {
        bytes.extend(((x.clamp(-1.0, 1.0) * 32_767.0) as i16).to_le_bytes());
    }
    let size = bytes.len() as u32;
    let mut file = Vec::new();
    file.extend(b"RIFF");
    file.extend((36 + size).to_le_bytes());
    file.extend(b"WAVEfmt \x10\0\0\0\x01\0\x02\0");
    file.extend((SR as u32).to_le_bytes());
    file.extend((SR as u32 * 4).to_le_bytes());
    file.extend(b"\x04\0\x10\0data");
    file.extend(size.to_le_bytes());
    file.extend(bytes);
    std::fs::write(format!("{folder}/stem-{name}.wav"), file).expect("writing a render");
}
