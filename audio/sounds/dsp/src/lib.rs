//! What the sounds share. Nothing here allocates, locks or panics.

#[cfg(feature = "measure")]
pub mod measure;

pub use awsm_audio_worklet::{ParamDesc, Params, Processor, MAX_FRAMES};

pub const TAU: f32 = core::f32::consts::TAU;
/// Slow things (coefficients, envelopes, smoothing) are worked out once for this many
/// samples.
pub const SLICE: usize = 16;

// ── Chance ──────────────────────────────────────────────────────────────────

/// Random numbers, the same every time for the same seed.
#[derive(Clone, Copy)]
pub struct Rng(u32);

impl Rng {
    pub fn new(seed: u32) -> Self {
        Rng(seed.wrapping_mul(0x9e37_79b9) | 1)
    }
    #[inline]
    fn next(&mut self) -> u32 {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 17;
        self.0 ^= self.0 << 5;
        self.0
    }
    /// -1 .. 1: white noise.
    #[inline]
    pub fn bi(&mut self) -> f32 {
        self.next() as i32 as f32 * (1.0 / 2_147_483_648.0)
    }
    /// 0 .. 1.
    #[inline]
    pub fn uni(&mut self) -> f32 {
        (self.next() >> 8) as f32 * (1.0 / 16_777_216.0)
    }
    #[inline]
    pub fn range(&mut self, lo: f32, hi: f32) -> f32 {
        lo + (hi - lo) * self.uni()
    }
    /// `value`, up to `part` more or less (a ratio).
    #[inline]
    pub fn vary(&mut self, value: f32, part: f32) -> f32 {
        value * (1.0 + part * self.bi())
    }
    /// Whether something that happens `rate` times a second happens in `seconds`.
    #[inline]
    pub fn happens(&mut self, rate: f32, seconds: f32) -> bool {
        self.uni() < rate * seconds
    }
}

// ── Numbers ─────────────────────────────────────────────────────────────────

#[inline]
pub fn lerp(a: f32, b: f32, t: f32) -> f32 {
    a + (b - a) * t
}
/// 0 at `lo`, 1 at `hi`, held at both ends.
#[inline]
pub fn ramp(x: f32, lo: f32, hi: f32) -> f32 {
    ((x - lo) / (hi - lo)).clamp(0.0, 1.0)
}
/// The same with soft ends.
#[inline]
pub fn smooth(x: f32, lo: f32, hi: f32) -> f32 {
    let t = ramp(x, lo, hi);
    t * t * (3.0 - 2.0 * t)
}
/// From `a` to `b` in equal ratios, for frequencies.
#[inline]
pub fn glide(a: f32, b: f32, t: f32) -> f32 {
    a * (b / a).powf(t)
}
/// e to the power of a number up to 0, a good deal faster than `exp()` in wasm.
#[inline]
fn shrink(x: f32) -> f32 {
    let x = (x * core::f32::consts::LOG2_E).clamp(-120.0, 0.0);
    // The whole powers of two go straight into the exponent.
    let whole = (x + 0.5).floor();
    let r = (x - whole) * core::f32::consts::LN_2;
    let part = 1.0
        + r * (1.0
            + r * (1.0 / 2.0
                + r * (1.0 / 6.0 + r * (1.0 / 24.0 + r * (1.0 / 120.0 + r * (1.0 / 720.0))))));
    part * f32::from_bits(((127 + whole as i32) as u32) << 23)
}
/// The tangent from 0 to 0.45 pi, all a filter needs.
#[inline]
fn tangent(x: f32) -> f32 {
    let y = x * x;
    let sin = 1.0 + y * (-1.0 / 6.0 + y * (1.0 / 120.0 + y * (-1.0 / 5040.0 + y / 362_880.0)));
    let cos = 1.0
        + y * (-1.0 / 2.0
            + y * (1.0 / 24.0 + y * (-1.0 / 720.0 + y * (1.0 / 40_320.0 - y / 3_628_800.0))));
    x * sin / cos
}
/// How much of the way a smoothed value goes in `n` samples, for a time constant.
#[inline]
pub fn toward(seconds: f32, n: usize, sr: f32) -> f32 {
    1.0 - shrink(-(n as f32) / (seconds.max(1.0e-5) * sr))
}
/// The factor for each sample that dies away to a thousandth (-60 dB) in `seconds`.
#[inline]
pub fn decay(seconds: f32, sr: f32) -> f32 {
    shrink(-6.907_755 / (seconds.max(1.0e-4) * sr))
}
/// sin(2π · phase) for a phase of 0 .. 1.
#[inline]
pub fn sin1(phase: f32) -> f32 {
    let x = 2.0 * phase - 1.0; // -1 .. 1, half a turn off
    let y = 4.0 * x * (1.0 - x.abs());
    -(0.225 * (y * y.abs() - y) + y)
}
/// Moves a phase on, and keeps it in 0 .. 1.
#[inline]
pub fn turn(phase: &mut f32, step: f32) {
    *phase += step;
    if *phase >= 1.0 {
        *phase -= 1.0;
    }
}
/// What is quieter than this (-300 dB) is over.
const GONE: f32 = 1.0e-15;
/// What rings is over earlier (-120 dB): nobody hears the rest, and it takes as long again.
const FAINT: f32 = 1.0e-6;
/// Everything that dies away goes through here, so that it ends at exactly 0. By itself it
/// would shrink for ever, and with numbers under 1e-38 some processors take a hundred
/// times as long: enough to make the sound drop out.
#[inline]
pub fn settle(x: f32) -> f32 {
    if x.abs() < GONE {
        0.0
    } else {
        x
    }
}
/// A ceiling at ±1 that is reached softly; nearly nothing changes below ±0.4.
#[inline]
pub fn soft(x: f32) -> f32 {
    let x = x.clamp(-3.0, 3.0);
    x * (27.0 + x * x) / (27.0 + 9.0 * x * x)
}

// ── Filters ─────────────────────────────────────────────────────────────────

/// 6 dB an octave. `k` from [`OnePole::k`].
#[derive(Clone, Copy, Default)]
pub struct OnePole(pub f32);

impl OnePole {
    #[inline]
    pub fn k(hz: f32, sr: f32) -> f32 {
        1.0 - shrink(-TAU * hz.min(0.45 * sr) / sr)
    }
    #[inline]
    pub fn low(&mut self, x: f32, k: f32) -> f32 {
        self.0 = settle(self.quick(x, k));
        self.0
    }
    /// `low` for who calls `settle` on it now and then, once a block or more often.
    #[inline]
    fn quick(&mut self, x: f32, k: f32) -> f32 {
        self.0 += k * (x - self.0);
        self.0
    }
    #[inline]
    pub fn high(&mut self, x: f32, k: f32) -> f32 {
        x - self.low(x, k)
    }
}

/// A state-variable filter that may be swept while it runs. `band` has a gain of 1 at
/// its middle.
#[derive(Clone, Copy, Default)]
pub struct Svf {
    a: f32,
    b: f32,
}
#[derive(Clone, Copy, Default)]
pub struct SvfK {
    k: f32,
    a1: f32,
    a2: f32,
    a3: f32,
}
#[derive(Clone, Copy, Default)]
pub struct Bands {
    pub low: f32,
    pub band: f32,
    pub high: f32,
}

impl SvfK {
    pub fn new(hz: f32, q: f32, sr: f32) -> Self {
        let g = tangent(core::f32::consts::PI * hz.clamp(5.0, 0.45 * sr) / sr);
        let k = 1.0 / q.max(0.05);
        let a1 = 1.0 / (1.0 + g * (g + k));
        SvfK {
            k,
            a1,
            a2: g * a1,
            a3: g * g * a1,
        }
    }
}

impl Svf {
    #[inline]
    pub fn run(&mut self, x: f32, k: &SvfK) -> Bands {
        let v3 = x - self.b;
        let v1 = k.a1 * self.a + k.a2 * v3;
        let v2 = self.b + k.a2 * self.a + k.a3 * v3;
        self.a = 2.0 * v1 - self.a;
        self.b = 2.0 * v2 - self.b;
        // Together: while it rings, each of them goes through 0 again and again.
        if self.a.abs() + self.b.abs() < GONE {
            *self = Svf::default();
        }
        Bands {
            low: v2,
            band: k.k * v1,
            high: x - k.k * v1 - v2,
        }
    }
}

// ── What rings ──────────────────────────────────────────────────────────────

/// Up to N things that ring when they are pushed: the modes of a panel, a bell or a
/// plank. Side by side in memory, so that the compiler does several at once.
#[derive(Clone, Copy)]
pub struct Modes<const N: usize> {
    y1: [f32; N],
    y2: [f32; N],
    a1: [f32; N],
    a2: [f32; N],
    gain: [f32; N],
    /// Counts the pushes: whether it still rings is looked up every 16th.
    pushes: u32,
    /// Nothing moves, so that without a push there is nothing to do.
    rests: bool,
}

impl<const N: usize> Default for Modes<N> {
    fn default() -> Self {
        Modes {
            y1: [0.0; N],
            y2: [0.0; N],
            a1: [0.0; N],
            a2: [0.0; N],
            gain: [0.0; N],
            pushes: 0,
            rests: true,
        }
    }
}

impl<const N: usize> Modes<N> {
    /// Mode `i`: its pitch, how long until it has died away, and how loud a push of
    /// one sample of 1 makes it.
    pub fn set(&mut self, i: usize, hz: f32, seconds: f32, gain: f32, sr: f32) {
        if hz >= 0.45 * sr || hz <= 0.0 {
            self.a1[i] = 0.0;
            self.a2[i] = 0.0;
            self.gain[i] = 0.0;
            return;
        }
        let r = decay(seconds, sr);
        let w = TAU * hz / sr;
        self.a1[i] = 2.0 * r * w.cos();
        self.a2[i] = -r * r;
        self.gain[i] = gain * w.sin();
    }
    #[inline]
    pub fn push(&mut self, force: f32) -> f32 {
        if self.rests && force == 0.0 {
            return 0.0;
        }
        self.rests = false;
        let mut sum = 0.0;
        for i in 0..N {
            let y = self.a1[i] * self.y1[i] + self.a2[i] * self.y2[i] + self.gain[i] * force;
            self.y2[i] = self.y1[i];
            self.y1[i] = y;
            sum += y;
        }
        self.pushes = self.pushes.wrapping_add(1);
        if self.pushes.is_multiple_of(SLICE as u32) {
            self.settle();
        }
        sum
    }
    fn settle(&mut self) {
        self.rests = true;
        for (y1, y2) in self.y1.iter_mut().zip(self.y2.iter_mut()) {
            if y1.abs() + y2.abs() < FAINT {
                (*y1, *y2) = (0.0, 0.0);
            } else {
                self.rests = false;
            }
        }
    }
    pub fn still(&mut self) {
        self.y1 = [0.0; N];
        self.y2 = [0.0; N];
        self.rests = true;
    }
}

/// A pipe or a gap: what goes in comes out N samples later at most.
#[derive(Clone)]
pub struct Delay<const N: usize> {
    buffer: [f32; N],
    at: usize,
}

impl<const N: usize> Default for Delay<N> {
    fn default() -> Self {
        Delay {
            buffer: [0.0; N],
            at: 0,
        }
    }
}

impl<const N: usize> Delay<N> {
    #[inline]
    pub fn read(&self, samples: usize) -> f32 {
        self.buffer[(self.at + N - samples.clamp(1, N)) % N]
    }
    #[inline]
    pub fn write(&mut self, x: f32) {
        self.buffer[self.at] = x;
        self.at = (self.at + 1) % N;
    }
}

/// A blow: a push that lasts `seconds`, shaped like half a wave. The shorter, the
/// brighter what it hits.
#[derive(Clone, Copy, Default)]
pub struct Blow {
    phase: f32,
    step: f32,
    force: f32,
}

impl Blow {
    pub fn new(seconds: f32, force: f32, sr: f32) -> Self {
        let step = 1.0 / (seconds * sr).max(1.0);
        // The same push whatever its length.
        Blow {
            phase: 0.0,
            step,
            force: force * step * 1.57,
        }
    }
    #[inline]
    pub fn step(&mut self) -> f32 {
        if self.phase >= 1.0 || self.force == 0.0 {
            return 0.0;
        }
        let y = sin1(0.5 * self.phase) * self.force;
        self.phase += self.step;
        y
    }
    pub fn done(&self) -> bool {
        self.phase >= 1.0 || self.force == 0.0
    }
}

/// Something loud that dies away by itself: level times a factor each sample.
#[derive(Clone, Copy, Default)]
pub struct Fade {
    pub level: f32,
    factor: f32,
}

impl Fade {
    pub fn new(level: f32, seconds: f32, sr: f32) -> Self {
        Fade {
            level,
            factor: decay(seconds, sr),
        }
    }
    #[inline]
    pub fn step(&mut self) -> f32 {
        let y = self.level;
        self.level = settle(self.level * self.factor);
        y
    }
}

// ── The way out ─────────────────────────────────────────────────────────────

/// The last thing every voice does: what no speaker plays (under 38 Hz) is taken out, the
/// air between it and you takes the highs, then comes its level, which never jumps.
#[derive(Clone, Copy, Default)]
pub struct Out {
    left: [OnePole; 2],
    right: [OnePole; 2],
    floor: [[OnePole; 2]; 2],
    deep: f32,
    k: f32,
    gain: f32,
    step: f32,
    fresh: bool,
}

impl Out {
    /// Once a block. `air`: 0 right here, 1 far away or behind something.
    pub fn set(&mut self, air: f32, gain: f32, frames: usize, sr: f32) {
        self.deep = OnePole::k(38.0, sr);
        self.k = OnePole::k(glide(19_000.0, 900.0, air.clamp(0.0, 1.0)), sr);
        let gain = gain.clamp(0.0, 4.0);
        self.gain = settle(self.gain);
        for pole in [&mut self.left, &mut self.right]
            .into_iter()
            .chain(&mut self.floor)
            .flatten()
        {
            pole.0 = settle(pole.0);
        }
        if !self.fresh {
            self.fresh = true;
            self.gain = gain;
        }
        self.step = (gain - self.gain) / frames.max(1) as f32;
    }
    /// A one-shot that starts now is at its level at once.
    pub fn jump(&mut self) {
        self.fresh = false;
        self.left = Default::default();
        self.right = Default::default();
        self.floor = Default::default();
    }
    #[inline]
    pub fn run(&mut self, l: f32, r: f32) -> (f32, f32) {
        self.gain += self.step;
        let (k, deep) = (self.k, self.deep);
        let [fl, fr] = &mut self.floor;
        let l = l - fl[0].quick(l, deep);
        let l = l - fl[1].quick(l, deep);
        let r = r - fr[0].quick(r, deep);
        let r = r - fr[1].quick(r, deep);
        let a = self.left[0].quick(l, k);
        let l = self.left[1].quick(a, k);
        let b = self.right[0].quick(r, k);
        let r = self.right[1].quick(b, k);
        (soft(l * self.gain), soft(r * self.gain))
    }
}

/// What a worklet writes to, both sides at once.
pub fn silence(output: &mut [&mut [f32]]) {
    for channel in output.iter_mut() {
        channel.fill(0.0);
    }
}

/// Makes the module's exports, but only where the crate is built as a module: the
/// page's own crate links the same crates for their parameter lists.
#[macro_export]
macro_rules! worklet {
    ($ty:ty) => {
        #[cfg(all(target_arch = "wasm32", feature = "module"))]
        ::awsm_audio_worklet::awsm_worklet!($ty);
    };
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_quick_ways_are_as_good_as_the_slow_ones() {
        for i in 0..=2000 {
            let x = i as f32 / 2000.0;
            let (a, b) = (tangent(1.4137 * x), (1.4137 * x).tan());
            assert!((a - b).abs() <= 1.0e-5 * b, "tan: {a} {b}");
            let (a, b) = (shrink(-20.0 * x), (-20.0 * x).exp());
            assert!((a - b).abs() <= 3.0e-6 * b, "exp: {a} {b}");
        }
        assert_eq!(shrink(0.0), 1.0);
    }

    #[test]
    fn sine_is_a_sine() {
        for i in 0..100 {
            let p = i as f32 / 100.0;
            assert!((sin1(p) - (TAU * p).sin()).abs() < 0.002, "{p}");
        }
    }

    #[test]
    fn a_mode_rings_at_its_pitch_and_dies_in_its_time() {
        let sr = 48_000.0;
        let mut m = Modes::<1>::default();
        m.set(0, 1000.0, 0.5, 1.0, sr);
        let out: Vec<f32> = (0..48_000)
            .map(|i| m.push(if i == 0 { 1.0 } else { 0.0 }))
            .collect();
        let crossings = out[..4800]
            .windows(2)
            .filter(|w| w[0] < 0.0 && w[1] >= 0.0)
            .count();
        assert!((99..=101).contains(&crossings), "{crossings}");
        let top = |a: usize| out[a..a + 480].iter().fold(0.0f32, |m, x| m.max(x.abs()));
        let fall = 20.0 * (top(24_000) / top(0)).log10();
        assert!((-62.0..-57.0).contains(&fall), "{fall}");
    }

    /// Pushes it once and then leaves it alone for ten seconds.
    fn left_alone(mut step: impl FnMut(f32)) {
        for i in 0..480_000 {
            step(if i < 40 { 1.0 } else { 0.0 });
        }
    }

    #[test]
    fn what_dies_away_ends_at_exactly_nothing() {
        let sr = 48_000.0;
        // Slow and quick ones: what is left has to be 0, and not a number so small that
        // counting with it is slow.
        for hz in [8.0, 60.0, 900.0, 19_000.0] {
            let mut p = OnePole::default();
            left_alone(|x| {
                p.low(x, OnePole::k(hz, sr));
            });
            assert_eq!(p.0, 0.0, "one pole, {hz} Hz");
        }
        for (hz, q) in [(27.0, 0.5), (210.0, 0.5), (1050.0, 6.0), (15_000.0, 0.7)] {
            let mut f = Svf::default();
            left_alone(|x| {
                f.run(x, &SvfK::new(hz, q, sr));
            });
            assert_eq!((f.a, f.b), (0.0, 0.0), "filter, {hz} Hz");
        }
        let mut m = Modes::<4>::default();
        for (i, (hz, seconds)) in [(61.0, 0.7), (440.0, 0.3), (3800.0, 0.02), (9000.0, 0.001)]
            .into_iter()
            .enumerate()
        {
            m.set(i, hz, seconds, 1.0, sr);
        }
        left_alone(|x| {
            m.push(x);
        });
        assert_eq!((m.y1, m.y2), ([0.0; 4], [0.0; 4]), "modes");
        for air in [0.0, 1.0] {
            let (mut out, mut i) = (Out::default(), 0);
            left_alone(|x| {
                if i % MAX_FRAMES == 0 {
                    out.set(air, 1.0, MAX_FRAMES, sr);
                }
                i += 1;
                out.run(x, x);
            });
            let poles = [out.left, out.right, out.floor[0], out.floor[1]];
            assert!(poles.iter().flatten().all(|p| p.0 == 0.0), "out, {air}");
        }
        for seconds in [0.004, 0.75] {
            let mut f = Fade::new(1.0, seconds, sr);
            left_alone(|_| {
                f.step();
            });
            assert_eq!(f.level, 0.0, "fade, {seconds} s");
        }
    }

    #[test]
    fn what_rests_can_be_pushed_again() {
        let mut m = Modes::<1>::default();
        m.set(0, 440.0, 0.02, 1.0, 48_000.0);
        let mut ring = || {
            let first = m.push(1.0);
            (0..24_000).fold(first.abs(), |most, _| most.max(m.push(0.0).abs()))
        };
        let once = ring();
        assert!(once > 0.0);
        assert_eq!(once, ring());
    }
}
