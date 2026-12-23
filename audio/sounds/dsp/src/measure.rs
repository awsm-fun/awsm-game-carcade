//! Rendering to files, and what can be said about a sound without hearing it.

use crate::{Params, Processor, MAX_FRAMES};

pub const SR: f32 = 48_000.0;

pub type Stereo = Vec<[f32; 2]>;

/// Runs a processor for `seconds`. `drive` sets the parameters (in the order of
/// `PARAMS`, already at their defaults) before each block, given the time.
pub fn run<P: Processor>(seconds: f32, mut drive: impl FnMut(f32, &mut [f32])) -> Stereo {
    let mut p = P::new(SR);
    let mut values: Vec<f32> = P::PARAMS.iter().map(|p| p.default).collect();
    let (mut l, mut r) = ([0.0f32; MAX_FRAMES], [0.0f32; MAX_FRAMES]);
    let none = [0.0f32; MAX_FRAMES];
    let mut out = Vec::new();
    for block in 0..(seconds * SR) as usize / MAX_FRAMES {
        drive((block * MAX_FRAMES) as f32 / SR, &mut values);
        p.process(
            &[&none, &none],
            &mut [&mut l, &mut r],
            &Params { values: &values },
        );
        out.extend(l.iter().zip(&r).map(|(a, b)| [*a, *b]));
    }
    out
}

/// The place of a parameter, by name.
pub fn param<P: Processor>(name: &str) -> usize {
    P::PARAMS
        .iter()
        .position(|p| p.name == name)
        .unwrap_or_else(|| panic!("no parameter {name}"))
}

pub fn db(x: f32) -> f32 {
    20.0 * x.max(1.0e-7).log10()
}

pub struct Report {
    pub peak: f32,
    /// The loudest 50 ms.
    pub loud: f32,
    pub rms: f32,
    /// ms from the first sound to the loudest 1 ms.
    pub attack: f32,
    /// Seconds from the loudest until 20 and 40 dB below it, for good.
    pub fall20: f32,
    pub fall40: f32,
    /// Hz: the middle of the energy.
    pub centre: f32,
    /// dB below the whole: under 100, 100-400, 400-1600, 1600-6000 Hz, above.
    pub bands: [f32; 5],
}

pub fn report(s: &[[f32; 2]]) -> Report {
    let mono: Vec<f32> = s.iter().map(|x| 0.5 * (x[0] + x[1])).collect();
    let peak = s
        .iter()
        .fold(0.0f32, |m, x| m.max(x[0].abs()).max(x[1].abs()));
    let level = |x: &[f32]| (x.iter().map(|v| v * v).sum::<f32>() / x.len().max(1) as f32).sqrt();
    let short: Vec<f32> = mono.chunks(48).map(level).collect();
    let loud = mono.chunks(2400).map(level).fold(0.0, f32::max);
    let top = short.iter().cloned().fold(0.0, f32::max);
    let at = short.iter().position(|x| *x == top).unwrap_or(0);
    let start = short.iter().position(|x| *x > 0.01 * top).unwrap_or(0);
    let falls = |part: f32| {
        let last = short.iter().rposition(|x| *x > part * top).unwrap_or(0);
        last.saturating_sub(at) as f32 * 0.001
    };
    let mut power = vec![0.0f64; 4096];
    for chunk in mono.chunks(4096) {
        let mut re = vec![0.0f64; 8192];
        for (i, x) in chunk.iter().enumerate() {
            let w = 0.5 - 0.5 * (std::f64::consts::TAU * i as f64 / 4096.0).cos();
            re[i] = *x as f64 * w;
        }
        let mut im = vec![0.0f64; 8192];
        fft(&mut re, &mut im);
        for i in 0..4096 {
            power[i] += re[i] * re[i] + im[i] * im[i];
        }
    }
    let hz = |i: usize| i as f64 * SR as f64 / 8192.0;
    let all: f64 = power.iter().sum::<f64>().max(1e-30);
    let centre = power
        .iter()
        .enumerate()
        .map(|(i, p)| hz(i) * p)
        .sum::<f64>()
        / all;
    let edges = [0.0, 100.0, 400.0, 1600.0, 6000.0, 24_000.0];
    let bands = std::array::from_fn(|b| {
        let part: f64 = (0..4096)
            .filter(|i| hz(*i) >= edges[b] && hz(*i) < edges[b + 1])
            .map(|i| power[i])
            .sum();
        (10.0 * (part / all).max(1e-9).log10()) as f32
    });
    Report {
        peak: db(peak),
        loud: db(loud),
        rms: db(level(&mono)),
        attack: at.saturating_sub(start) as f32,
        fall20: falls(0.1),
        fall40: falls(0.01),
        centre: centre as f32,
        bands,
    }
}

fn fft(re: &mut [f64], im: &mut [f64]) {
    let n = re.len();
    let mut j = 0;
    for i in 1..n {
        let mut bit = n >> 1;
        while j & bit != 0 {
            j ^= bit;
            bit >>= 1;
        }
        j |= bit;
        if i < j {
            re.swap(i, j);
            im.swap(i, j);
        }
    }
    let mut len = 2;
    while len <= n {
        let a = -std::f64::consts::TAU / len as f64;
        for i in (0..n).step_by(len) {
            for k in 0..len / 2 {
                let (s, c) = (a * k as f64).sin_cos();
                let (x, y) = (i + k, i + k + len / 2);
                let (tr, ti) = (re[y] * c - im[y] * s, re[y] * s + im[y] * c);
                re[y] = re[x] - tr;
                im[y] = im[x] - ti;
                re[x] += tr;
                im[x] += ti;
            }
        }
        len <<= 1;
    }
}

pub fn heading() {
    println!(
        "{:<26} {:>6} {:>6} {:>6} {:>7} {:>6} {:>6} {:>7}   under 100 / 400 / 1600 / 6000 / above (dB)",
        "", "peak", "50 ms", "rms", "attack", "-20", "-40", "centre"
    );
}

/// Writes `<folder>/<name>.wav` (16 bit) and prints a line about it.
pub fn save(folder: &str, name: &str, s: &[[f32; 2]]) -> Report {
    std::fs::create_dir_all(folder).expect("the folder for the renders");
    let mut b = Vec::with_capacity(44 + s.len() * 4);
    let size = (s.len() * 4) as u32;
    b.extend(b"RIFF");
    b.extend((36 + size).to_le_bytes());
    b.extend(b"WAVEfmt ");
    b.extend(16u32.to_le_bytes());
    b.extend(1u16.to_le_bytes());
    b.extend(2u16.to_le_bytes());
    b.extend((SR as u32).to_le_bytes());
    b.extend((SR as u32 * 4).to_le_bytes());
    b.extend(4u16.to_le_bytes());
    b.extend(16u16.to_le_bytes());
    b.extend(b"data");
    b.extend(size.to_le_bytes());
    for x in s.iter().flatten() {
        b.extend(((x.clamp(-1.0, 1.0) * 32_767.0) as i16).to_le_bytes());
    }
    std::fs::write(format!("{folder}/{name}.wav"), b).expect("writing a render");
    let r = report(s);
    let b = r.bands;
    println!(
        "{name:<26} {:>6.1} {:>6.1} {:>6.1} {:>5.0}ms {:>5.2}s {:>5.2}s {:>5.0}Hz   {:>5.1} {:>5.1} {:>5.1} {:>5.1} {:>5.1}",
        r.peak, r.loud, r.rms, r.attack, r.fall20, r.fall40, r.centre, b[0], b[1], b[2], b[3], b[4]
    );
    r
}

/// How long one second of sound takes to make here, in ms.
pub fn cost<P: Processor>(drive: impl FnMut(f32, &mut [f32])) -> f32 {
    let start = std::time::Instant::now();
    let out = run::<P>(4.0, drive);
    std::hint::black_box(&out);
    start.elapsed().as_secs_f32() * 1000.0 / 4.0
}
