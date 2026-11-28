//! Bounded performance log, type-0 Standard MIDI, and an offline WAV render.
//!
//! File writing belongs on a worker thread. The audio callback only records
//! events into the log through [`CaptureLog::push`].

use std::fs;
use std::path::Path;
use std::sync::Mutex;

use crate::engine::{render_voice, VoiceParams, VoiceState};
use crate::patch::ParseError;

pub const PPQ: u16 = 480;
const CAPACITY: usize = 16_384;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct MidiEvent {
    pub tick: u32,
    pub note_on: bool,
    pub channel: u8,
    pub note: u8,
    pub velocity: u8,
}

#[derive(Debug)]
pub struct CaptureLog {
    events: Mutex<Vec<MidiEvent>>,
}

impl CaptureLog {
    pub const fn new() -> Self {
        Self {
            events: Mutex::new(Vec::new()),
        }
    }

    pub fn clear(&self) {
        if let Ok(mut events) = self.events.lock() {
            events.clear();
        }
    }

    pub fn push(&self, event: MidiEvent) -> bool {
        let Ok(mut events) = self.events.lock() else {
            return false;
        };
        if events.len() >= CAPACITY {
            events.remove(0);
        }
        events.push(event);
        true
    }

    pub fn snapshot(&self) -> Vec<MidiEvent> {
        self.events.lock().map(|events| events.clone()).unwrap_or_default()
    }
}

impl Default for CaptureLog {
    fn default() -> Self {
        Self::new()
    }
}

fn vlq(mut value: u32) -> Vec<u8> {
    let mut bytes = vec![(value & 0x7f) as u8];
    value >>= 7;
    while value > 0 {
        bytes.insert(0, ((value & 0x7f) as u8) | 0x80);
        value >>= 7;
    }
    bytes
}

/// Type-0 SMF with one tempo meta event and note on/off messages.
pub fn write_smf(events: &[MidiEvent], bpm: u32) -> Result<Vec<u8>, ParseError> {
    if !(20..=300).contains(&bpm) {
        return Err(ParseError {
            message: "BPM out of supported range".to_string(),
        });
    }
    let tempo = 60_000_000 / bpm;
    let mut messages: Vec<(u32, u8, Vec<u8>)> = vec![(
        0,
        0,
        vec![0xff, 0x51, 0x03, (tempo >> 16) as u8, (tempo >> 8) as u8, tempo as u8],
    )];
    for event in events {
        if event.channel > 15 || event.note > 127 {
            return Err(ParseError {
                message: "invalid MIDI event".to_string(),
            });
        }
        let status = if event.note_on && event.velocity > 0 {
            0x90 | event.channel
        } else {
            0x80 | event.channel
        };
        let velocity = if status & 0xf0 == 0x90 {
            event.velocity
        } else {
            0
        };
        let order = if status & 0xf0 == 0x90 { 1 } else { 0 };
        messages.push((
            event.tick,
            order,
            vec![status, event.note, velocity],
        ));
    }
    messages.sort_by_key(|message| (message.0, message.1));
    let mut track = Vec::new();
    let mut last = 0u32;
    for (tick, _, message) in &messages {
        track.extend(vlq(tick.saturating_sub(last)));
        track.extend(message);
        last = *tick;
    }
    track.extend([0x00, 0xff, 0x2f, 0x00]);
    let mut file = Vec::new();
    file.extend(b"MThd");
    file.extend(6u32.to_be_bytes());
    file.extend(0u16.to_be_bytes());
    file.extend(1u16.to_be_bytes());
    file.extend(PPQ.to_be_bytes());
    file.extend(b"MTrk");
    file.extend((track.len() as u32).to_be_bytes());
    file.extend(track);
    Ok(file)
}

/// Offline mono render used to prove a capture. This is not the live callback.
pub fn render_events(
    pcm: &[f32],
    params: &VoiceParams,
    events: &[MidiEvent],
    bpm: u32,
) -> Result<Vec<f32>, ParseError> {
    if pcm.len() < 2 {
        return Err(ParseError {
            message: "sample is too short".to_string(),
        });
    }
    let rate = 48_000u32;
    let end_tick = events.iter().map(|event| event.tick).max().unwrap_or(0);
    let seconds = f64::from(end_tick) * 60.0 / (f64::from(bpm) * f64::from(PPQ));
    let frames = ((seconds + 1.0) * f64::from(rate)) as usize + 1;
    if frames > rate as usize * 600 {
        return Err(ParseError {
            message: "render exceeds 10 minute safety limit".to_string(),
        });
    }
    let mut output = vec![0.0; frames];
    let mut pending: Vec<Option<MidiEvent>> = vec![None; 128];
    let mut notes = Vec::new();
    let mut ordered = events.to_vec();
    ordered.sort_by_key(|event| (event.tick, event.note_on));
    for event in ordered {
        if event.note_on && event.velocity > 0 {
            pending[event.note as usize] = Some(event);
        } else if let Some(start) = pending[event.note as usize].take() {
            notes.push((start, event.tick));
        }
    }
    for start in pending.into_iter().flatten() {
        notes.push((start, end_tick));
    }
    for (start, off_tick) in notes {
        let mut voice = VoiceState {
            active: true,
            note: start.note,
            velocity: start.velocity,
            pos: 0.0,
            elapsed: 0,
            release_at: u32::MAX,
            age: 1,
            wrapped: false,
        };
        let on = (f64::from(start.tick) * 60.0 / (f64::from(bpm) * f64::from(PPQ)) * f64::from(rate))
            as usize;
        let off = (f64::from(off_tick) * 60.0 / (f64::from(bpm) * f64::from(PPQ)) * f64::from(rate))
            as usize;
        let hold = off.saturating_sub(on);
        voice.release_at = hold as u32;
        let release_frames = if params.oneshot {
            rate as usize / 50
        } else {
            (params.release.max(0.0) * rate as f32).ceil() as usize
        };
        let looped = params.loop_end > params.loop_start.saturating_add(1);
        let span = if looped {
            pcm.len().max(hold + release_frames + 8)
        } else {
            pcm.len() + rate as usize
        };
        let end = frames.min(on + span);
        if on >= end {
            continue;
        }
        let mut piece = vec![0.0; end - on];
        render_voice(pcm, params, &mut voice, rate, &mut piece);
        for (index, sample) in piece.iter().enumerate() {
            output[on + index] += *sample;
        }
    }
    Ok(output)
}

pub fn write_wav_mono(path: &Path, samples: &[f32]) -> Result<(), ParseError> {
    let mut data = Vec::with_capacity(samples.len() * 2);
    for sample in samples {
        let clamped = sample.clamp(-1.0, 0.999969);
        data.extend(((clamped * 32767.0).round() as i16).to_le_bytes());
    }
    let mut bytes = Vec::new();
    bytes.extend(b"RIFF");
    bytes.extend((36 + data.len() as u32).to_le_bytes());
    bytes.extend(b"WAVE");
    bytes.extend(b"fmt ");
    bytes.extend(16u32.to_le_bytes());
    bytes.extend(1u16.to_le_bytes());
    bytes.extend(1u16.to_le_bytes());
    bytes.extend(48_000u32.to_le_bytes());
    bytes.extend((48_000u32 * 2).to_le_bytes());
    bytes.extend(2u16.to_le_bytes());
    bytes.extend(16u16.to_le_bytes());
    bytes.extend(b"data");
    bytes.extend((data.len() as u32).to_le_bytes());
    bytes.extend(data);
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent).map_err(|err| ParseError {
            message: format!("cannot create {}: {err}", parent.display()),
        })?;
    }
    fs::write(path, bytes).map_err(|err| ParseError {
        message: format!("cannot write {}: {err}", path.display()),
    })
}

/// Write `take.mid` and `take.wav` under `directory`. Does not touch MPC projects.
pub fn write_take(
    directory: &Path,
    events: &[MidiEvent],
    pcm: &[f32],
    params: &VoiceParams,
    bpm: u32,
) -> Result<(), ParseError> {
    let midi = write_smf(events, bpm)?;
    let audio = render_events(pcm, params, events, bpm)?;
    fs::create_dir_all(directory).map_err(|err| ParseError {
        message: format!("cannot create {}: {err}", directory.display()),
    })?;
    fs::write(directory.join("take.mid"), midi).map_err(|err| ParseError {
        message: err.to_string(),
    })?;
    write_wav_mono(&directory.join("take.wav"), &audio)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn smf_header_and_bounded_log() {
        let bytes = write_smf(
            &[
                MidiEvent {
                    tick: 0,
                    note_on: true,
                    channel: 0,
                    note: 60,
                    velocity: 100,
                },
                MidiEvent {
                    tick: 240,
                    note_on: false,
                    channel: 0,
                    note: 60,
                    velocity: 0,
                },
            ],
            120,
        )
        .unwrap();
        assert_eq!(&bytes[0..4], b"MThd");
        let log = CaptureLog::new();
        assert!(log.push(MidiEvent {
            tick: 0,
            note_on: true,
            channel: 0,
            note: 60,
            velocity: 90,
        }));
        assert_eq!(log.snapshot().len(), 1);
    }
}
