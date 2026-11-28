//! When RmPLR handles an event, and when the stock app keeps it.
//!
//! Mode off forwards pads, notes, and the encoder. The loaded project is not
//! part of this decision: the caller must not write project files either way.

/// SHIFT + PLUS. Same codes as `mpc-sample-sdk` 0.8.0.
pub const BUTTON_PLUS: u32 = 0x36;
pub const BUTTON_MINUS: u32 = 0x37;
pub const BUTTON_DATA: u32 = 0x6f;
pub const BUTTON_SAMPLE_RECORD: u32 = 0x49;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ButtonEffect {
    Forward,
    Consume,
    ToggleMode,
    RandomAll,
    RerollSet,
    Capture,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ButtonLatch {
    pub plus_eaten: bool,
}

pub fn on_button(
    mode: bool,
    ready: bool,
    shift: bool,
    code: u32,
    pressed: bool,
    latch: &mut ButtonLatch,
) -> ButtonEffect {
    if code == BUTTON_PLUS {
        if pressed && shift {
            latch.plus_eaten = true;
            return ButtonEffect::ToggleMode;
        }
        if !pressed && latch.plus_eaten {
            latch.plus_eaten = false;
            return ButtonEffect::Consume;
        }
    }
    if !mode || !pressed {
        return ButtonEffect::Forward;
    }
    if code == BUTTON_DATA && ready {
        return ButtonEffect::RandomAll;
    }
    if shift && code == BUTTON_MINUS && ready {
        return ButtonEffect::RerollSet;
    }
    if shift && code == BUTTON_SAMPLE_RECORD && ready {
        return ButtonEffect::Capture;
    }
    ButtonEffect::Forward
}

pub fn owns_performance(mode: bool, ready: bool) -> bool {
    mode && ready
}

/// Who handles a pad.
///
/// The stock pad handler is what SEQ RECORD stores, and it also starts the
/// pad's own sample. It runs inline on the callback that is about to release
/// the audio block, so calling it held every RmPLR hit until that work
/// finished. A ready performance only voices RmPLR.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PadRoute {
    /// Mode is off, or the sample is not ready. The stock app owns the pad.
    Stock,
    /// RmPLR plays the pad and the stock handler does not run.
    Voice,
}

pub fn pad_route(mode: bool, ready: bool) -> PadRoute {
    if owns_performance(mode, ready) {
        PadRoute::Voice
    } else {
        PadRoute::Stock
    }
}

/// Who handles an external MIDI note.
///
/// An internal note is sequence playback and stays with the stock app, so an
/// existing beat is not replaced. An external note is voiced here. Forwarding
/// it as well runs the stock engine on the same callback and delays the hit.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum NoteRoute {
    Stock,
    Voice,
}

pub fn note_route(mode: bool, ready: bool, external: bool) -> NoteRoute {
    if external && owns_performance(mode, ready) {
        NoteRoute::Voice
    } else {
        NoteRoute::Stock
    }
}

/// Pad index 0 plays MIDI note 48 (C3). The sixteen pads are one chromatic octave.
pub fn pad_note(pad: i32) -> Option<u8> {
    if (0..16).contains(&pad) {
        Some(48 + pad as u8)
    } else {
        None
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stock_keeps_pads_until_a_sample_is_ready() {
        assert!(!owns_performance(false, true));
        assert!(!owns_performance(true, false));
        assert!(owns_performance(true, true));
    }

    #[test]
    fn shift_plus_toggles_and_eats_the_release() {
        let mut latch = ButtonLatch::default();
        assert_eq!(
            on_button(false, false, true, BUTTON_PLUS, true, &mut latch),
            ButtonEffect::ToggleMode
        );
        assert_eq!(
            on_button(true, false, false, BUTTON_PLUS, false, &mut latch),
            ButtonEffect::Consume
        );
        assert_eq!(
            on_button(true, true, false, BUTTON_DATA, true, &mut latch),
            ButtonEffect::RandomAll
        );
    }

    #[test]
    fn pads_start_at_c3() {
        assert_eq!(pad_note(0), Some(48));
        assert_eq!(pad_note(15), Some(63));
        assert_eq!(pad_note(16), None);
    }

    #[test]
    fn a_ready_performance_voices_the_pad_without_the_stock_handler() {
        assert_eq!(pad_route(false, true), PadRoute::Stock);
        assert_eq!(pad_route(true, false), PadRoute::Stock);
        assert_eq!(pad_route(true, true), PadRoute::Voice);
    }

    #[test]
    fn external_notes_are_voiced_and_playback_stays_stock() {
        assert_eq!(note_route(true, true, true), NoteRoute::Voice);
        assert_eq!(note_route(true, true, false), NoteRoute::Stock);
        assert_eq!(note_route(false, true, true), NoteRoute::Stock);
    }
}
