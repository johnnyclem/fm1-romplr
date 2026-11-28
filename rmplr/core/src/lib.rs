//! Host-testable RmPLR engine.
//!
//! The MPC adapter in `rmplr-mod` calls this crate. Nothing here links the
//! Akai application or writes a project file.

pub mod capture;
pub mod card;
pub mod catalog;
pub mod engine;
pub mod patch;
pub mod policy;

pub use capture::{write_smf, write_take, CaptureLog, MidiEvent};
pub use card::{mount_points, pick_library_mount};
pub use catalog::{build_sets, family_of, generate_set, role_of, select_patch, SetChoice};
pub use engine::{velocity_byte, AudioBridge, VoiceParams, VOICES};
pub use patch::{load_patch, parse_patch, read_bank, Patch};
pub use policy::{
    note_route, on_button, owns_performance, pad_note, pad_route, ButtonEffect, ButtonLatch,
    NoteRoute, PadRoute,
};
