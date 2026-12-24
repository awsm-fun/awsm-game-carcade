//! The game's sound: one audio worklet.
//!
//! * [`layout`]: the game's numbers, by place. Checked against the C headers.
//! * [`director`]: decides. With every frame of the game it reads what each car does to
//!   itself and to the ground, with every event what happened, and says which voice does
//!   what.
//! * [`voices`]: which voices there are, and how a voice is told something.
//! * [`mixer`]: runs them, puts each where it is around you, and mixes.
//!
//! The page (dom/audio.js) sends numbers and gets sound: `web/worklet.js` stands between.
//! `task audio:mix` runs the same mixer on a recorded match, into a file.

pub mod director;
pub mod layout;
pub mod mixer;
#[cfg(test)]
mod scene;
pub mod voices;

/// What web/worklet.js calls. The browser runs all of it on one thread.
#[cfg(target_arch = "wasm32")]
mod module {
    use crate::mixer::{Mixer, BLOCK};
    use std::cell::RefCell;

    /// As many numbers as one message may have.
    const INBOX: usize = 512;

    struct Module {
        mixer: Mixer,
        inbox: [f32; INBOX],
        input: [[f32; BLOCK]; 2],
        output: [[f32; BLOCK]; 2],
    }

    thread_local! {
        static MODULE: RefCell<Option<Box<Module>>> = const { RefCell::new(None) };
    }

    fn with<T: Default>(act: impl FnOnce(&mut Module) -> T) -> T {
        MODULE.with_borrow_mut(|m| m.as_deref_mut().map(act).unwrap_or_default())
    }

    /// First of all, once: everything there will ever be is made here.
    #[no_mangle]
    pub extern "C" fn start(sample_rate: f32) {
        let module = Module {
            mixer: Mixer::new(sample_rate),
            inbox: [0.0; INBOX],
            input: [[0.0; BLOCK]; 2],
            output: [[0.0; BLOCK]; 2],
        };
        MODULE.with_borrow_mut(|m| *m = Some(Box::new(module)));
    }

    // Where the worklet reads and writes: addresses, and how many numbers fit.
    #[no_mangle]
    pub extern "C" fn inbox() -> usize {
        with(|m| m.inbox.as_ptr() as usize)
    }
    #[no_mangle]
    pub extern "C" fn inbox_size() -> usize {
        INBOX
    }
    #[no_mangle]
    pub extern "C" fn input() -> usize {
        with(|m| m.input.as_ptr() as usize)
    }
    #[no_mangle]
    pub extern "C" fn output() -> usize {
        with(|m| m.output.as_ptr() as usize)
    }
    #[no_mangle]
    pub extern "C" fn block() -> usize {
        BLOCK
    }

    /// A message of `count` numbers is in the inbox.
    #[no_mangle]
    pub extern "C" fn tell(count: usize) {
        with(|m| m.mixer.tell(&m.inbox[..count.min(INBOX)]));
    }

    /// The next `BLOCK` samples, from the input (music) to the output.
    #[no_mangle]
    pub extern "C" fn run() {
        with(|m| {
            let [left, right] = &mut m.output;
            m.mixer.run(&m.input, left, right, |_, _, _| {});
        });
    }
}
