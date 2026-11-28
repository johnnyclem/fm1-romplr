//! Fixed 16-voice renderer.
//!
//! Note commands cross threads through a single-producer queue. The render
//! function does not allocate. Sample memory is swapped on the loader thread
//! and is not freed while a callback can still be reading it.

use std::cell::UnsafeCell;
use std::sync::atomic::{AtomicBool, AtomicPtr, AtomicU32, AtomicU8, AtomicUsize, Ordering};
use std::thread;
use std::time::{Duration, Instant};

use crate::patch::{zone_for, Patch};

pub const VOICES: usize = 16;
const QUEUE: usize = 128;
const CMD_ON: u32 = 1;
const CMD_OFF: u32 = 2;
const CMD_ALL_OFF: u32 = 3;
/// Longest PCM kept for one zone. Longer files play this prefix.
pub const MAX_ZONE_FRAMES: usize = 48_000 * 20;

#[derive(Clone, Copy, Debug)]
pub struct VoiceParams {
    pub root: u8,
    pub gain: f32,
    pub level: f32,
    pub oneshot: bool,
    pub attack: f32,
    pub decay: f32,
    pub sustain: f32,
    pub release: f32,
    pub sample_rate: u32,
    /// Source frames. `loop_end == 0` plays once. Otherwise a held note wraps
    /// the loud body of the sample so the sustain does not die at the file end.
    pub loop_start: u32,
    pub loop_end: u32,
    pub loop_fade: u32,
}

impl VoiceParams {
    pub fn from_patch(patch: &Patch, note: u8) -> Option<Self> {
        let zone = zone_for(patch, note)?;
        Some(Self {
            root: zone.root,
            gain: zone.gain,
            level: patch.level,
            oneshot: patch.oneshot,
            attack: patch.attack,
            decay: patch.decay,
            sustain: patch.sustain,
            release: patch.release,
            sample_rate: 48_000,
            loop_start: 0,
            loop_end: 0,
            loop_fade: 0,
        })
    }

    /// Choose a sustain loop from the loud body of `pcm`. The loop is a short
    /// slice of that body, so a held note does not replay the decay.
    pub fn install_loop(&mut self, pcm: &[f32]) {
        let (start, end, fade) = sustain_loop(pcm, self.sample_rate);
        self.loop_start = start;
        self.loop_end = end;
        self.loop_fade = fade;
    }
}

/// Loop points in source frames. `(0, 0, 0)` means play once.
fn sustain_loop(pcm: &[f32], sample_rate: u32) -> (u32, u32, u32) {
    let n = pcm.len();
    if n < 128 {
        return (0, 0, 0);
    }
    let win = 480.min(n / 4).max(32);
    let hop = (win / 2).max(1);
    let mut peak = 0.0_f32;
    let mut offset = 0usize;
    while offset + win <= n {
        peak = peak.max(window_rms(pcm, offset, win));
        offset += hop;
    }
    if peak < 1.0e-4 {
        return (0, 0, 0);
    }
    let thresh = peak * 0.12;
    let mut last_loud = 0usize;
    offset = 0;
    let mut window_index = 0usize;
    while offset + win <= n {
        if window_rms(pcm, offset, win) >= thresh {
            last_loud = window_index;
        }
        offset += hop;
        window_index += 1;
    }
    let content_end = (last_loud * hop + win).min(n.saturating_sub(1));
    if content_end < 128 {
        return (0, 0, 0);
    }
    let mut loop_end = nearest_rise(pcm, content_end, false);
    if loop_end < 128 {
        loop_end = content_end;
    }
    if loop_end > n.saturating_sub(1) {
        loop_end = n.saturating_sub(1);
    }
    let min_span = 64.max(win);
    let attack = ((loop_end as f32) * 0.12).round() as usize;
    let attack = attack.min(loop_end.saturating_sub(min_span));
    let mut loop_start = nearest_rise(pcm, attack, true);
    if loop_end <= loop_start + 32 {
        loop_start = 0;
    }
    if loop_end <= loop_start + 32 {
        return (0, 0, 0);
    }
    focus_sustain(pcm, loop_start, loop_end, sample_rate)
}

/// Shrink a loud span to a short slice so the hold does not replay the decay.
fn focus_sustain(pcm: &[f32], start: usize, end: usize, sample_rate: u32) -> (u32, u32, u32) {
    if end <= start + 32 || end > pcm.len() {
        return (0, 0, 0);
    }
    let rate = sample_rate.max(8_000) as usize;
    let cap = (rate / 20).min(end - start);
    let attack = (end - start) / 8;
    let place_from = if end.saturating_sub(start + attack) > cap {
        start + attack
    } else {
        start
    };
    let mut best = place_from;
    let mut best_level = -1.0_f32;
    let step = (cap / 8).max(1);
    let mut cursor = place_from;
    if cursor + cap <= end {
        while cursor + cap <= end {
            let level = window_rms(pcm, cursor, cap);
            if level > best_level {
                best_level = level;
                best = cursor;
            }
            cursor += step;
        }
    } else {
        best = start;
    }
    let loop_end = if best + cap <= end { best + cap } else { end };
    let loop_start = if loop_end > cap { loop_end - cap } else { best };
    let span = loop_end - loop_start;
    if span < 32 {
        return (0, 0, 0);
    }
    let fade = (span / 8).min(256);
    let fade = if fade * 2 >= span { 0 } else { fade };
    (loop_start as u32, loop_end as u32, fade as u32)
}

fn window_rms(pcm: &[f32], offset: usize, win: usize) -> f32 {
    let mut acc = 0.0_f32;
    for sample in &pcm[offset..offset + win] {
        acc += sample * sample;
    }
    (acc / win as f32).sqrt()
}

/// Positive-going zero crossing near `index`. `forward` searches ahead.
fn nearest_rise(pcm: &[f32], index: usize, forward: bool) -> usize {
    let n = pcm.len();
    if n < 2 {
        return 0;
    }
    let window = 720.min(n - 1);
    if forward {
        let start = index.min(n - 2);
        let end = (start + window).min(n - 1);
        for i in start..end {
            if pcm[i] <= 0.0 && pcm[i + 1] > 0.0 {
                return i;
            }
        }
        return start;
    }
    let end = index.min(n - 1);
    let start = end.saturating_sub(window);
    let mut i = end;
    while i > start {
        if pcm[i - 1] <= 0.0 && pcm[i] > 0.0 {
            return i;
        }
        i -= 1;
    }
    end
}

#[derive(Clone, Copy, Debug)]
pub struct VoiceState {
    pub active: bool,
    pub note: u8,
    pub velocity: u8,
    pub pos: f32,
    pub elapsed: u32,
    pub release_at: u32,
    pub age: u32,
    /// The playhead has wrapped the sustain loop at least once.
    pub wrapped: bool,
}

impl VoiceState {
    const fn idle() -> Self {
        Self {
            active: false,
            note: 0,
            velocity: 0,
            pos: 0.0,
            elapsed: 0,
            release_at: u32::MAX,
            age: 0,
            wrapped: false,
        }
    }
}

pub fn envelope(params: &VoiceParams, seconds: f32) -> f32 {
    if params.attack > 0.0 && seconds < params.attack {
        return seconds / params.attack;
    }
    if params.decay > 0.0 && seconds < params.attack + params.decay {
        return 1.0 - (1.0 - params.sustain) * (seconds - params.attack) / params.decay;
    }
    params.sustain
}

/// Mix one voice into `out`. `out_rate` is the device rate.
///
/// A held note loops the loud body of the sample. Letting go of a one-shot
/// finishes the current pass. A gated note keeps looping under its release.
pub fn render_voice(
    pcm: &[f32],
    params: &VoiceParams,
    voice: &mut VoiceState,
    out_rate: u32,
    out: &mut [f32],
) {
    if !voice.active || out_rate == 0 || pcm.len() < 2 {
        return;
    }
    let speed = 2.0_f32.powf((f32::from(voice.note) - f32::from(params.root)) / 12.0)
        * (params.sample_rate as f32 / out_rate as f32);
    let velocity = f32::from(voice.velocity) / 127.0;
    let loop_start = params.loop_start as usize;
    let loop_end = params.loop_end as usize;
    let loop_fade = params.loop_fade as usize;
    let fade_ok = loop_fade > 0
        && loop_end > loop_start
        && loop_fade * 2 < loop_end - loop_start
        && loop_end <= pcm.len();
    let resume = if fade_ok {
        loop_start + loop_fade
    } else {
        loop_start
    };
    let can_loop = loop_end > resume + 1 && loop_end <= pcm.len();
    let span = if can_loop {
        loop_end as f32 - resume as f32
    } else {
        0.0
    };
    for (index, sample) in out.iter_mut().enumerate() {
        let frame = voice.elapsed.saturating_add(index as u32);
        let mut amp = envelope(params, frame as f32 / out_rate as f32);
        let released = voice.release_at != u32::MAX && frame >= voice.release_at;
        if !params.oneshot && released {
            if params.release <= 0.0 {
                voice.active = false;
                voice.elapsed = frame;
                return;
            }
            let into = (frame - voice.release_at) as f32 / out_rate as f32 / params.release;
            if into >= 1.0 {
                voice.active = false;
                voice.elapsed = frame;
                return;
            }
            amp *= 1.0 - into;
        }
        if params.oneshot && voice.wrapped && released {
            let into = (frame - voice.release_at) as f32 / out_rate as f32 / 0.02;
            if into >= 1.0 {
                voice.active = false;
                voice.elapsed = frame;
                return;
            }
            amp *= 1.0 - into;
        }
        let sustain = can_loop && span > 1.0 && !(params.oneshot && released);
        if sustain && voice.pos >= loop_end as f32 {
            let over = (voice.pos - loop_end as f32) % span;
            voice.pos = resume as f32 + over;
            voice.wrapped = true;
        }
        if !voice.pos.is_finite() || voice.pos < 0.0 {
            voice.active = false;
            return;
        }
        if !sustain && voice.pos + 1.0 >= pcm.len() as f32 {
            voice.active = false;
            voice.elapsed = frame;
            return;
        }
        let mut raw = sample_at(pcm, voice.pos);
        if sustain && fade_ok {
            let zone = (loop_end - loop_fade) as f32;
            if voice.pos >= zone && voice.pos < loop_end as f32 {
                let blend = (voice.pos - zone) / loop_fade as f32;
                let head = sample_at(pcm, loop_start as f32 + (voice.pos - zone));
                raw = raw * (1.0 - blend) + head * blend;
            }
        }
        *sample += raw * amp * params.level * params.gain * velocity;
        voice.pos += speed;
    }
    voice.elapsed = voice.elapsed.saturating_add(out.len() as u32);
}

fn sample_at(pcm: &[f32], pos: f32) -> f32 {
    if pcm.len() < 2 {
        return 0.0;
    }
    let max = (pcm.len() - 2) as f32;
    let pos = if pos.is_finite() { pos.clamp(0.0, max) } else { 0.0 };
    let i0 = pos.floor() as usize;
    let fraction = pos - i0 as f32;
    pcm[i0] * (1.0 - fraction) + pcm[i0 + 1] * fraction
}

/// Map a firmware velocity to 1..=127. Values in 0..=1 are treated as fractions.
pub fn velocity_byte(velocity: f32) -> u8 {
    if velocity <= 0.0 {
        return 0;
    }
    let scaled = if velocity <= 1.0 {
        velocity * 127.0
    } else {
        velocity
    };
    scaled.round().clamp(1.0, 127.0) as u8
}

/// Lock-free bridge between the UI thread and the audio callback.
pub struct AudioBridge {
    commands: [AtomicU32; QUEUE],
    write: AtomicUsize,
    read: AtomicUsize,
    voices: UnsafeCell<[VoiceState; VOICES]>,
    age: AtomicU32,
    busy: AtomicBool,
    sequence: AtomicU32,
    active_slot: AtomicU8,
    pointers: [AtomicPtr<f32>; 2],
    lengths: [AtomicU32; 2],
    root: AtomicU8,
    gain_bits: AtomicU32,
    level_bits: AtomicU32,
    oneshot: AtomicBool,
    attack_bits: AtomicU32,
    decay_bits: AtomicU32,
    sustain_bits: AtomicU32,
    release_bits: AtomicU32,
    loop_start: AtomicU32,
    loop_end: AtomicU32,
    loop_fade: AtomicU32,
    sample_rate: AtomicU32,
    audio_gen: AtomicU32,
    slot_live: [AtomicBool; 2],
    retired_gen: [AtomicU32; 2],
    buffers: UnsafeCell<[Vec<f32>; 2]>,
}

impl AudioBridge {
    pub const fn new() -> Self {
        Self {
            commands: [const { AtomicU32::new(0) }; QUEUE],
            write: AtomicUsize::new(0),
            read: AtomicUsize::new(0),
            voices: UnsafeCell::new([VoiceState::idle(); VOICES]),
            age: AtomicU32::new(1),
            busy: AtomicBool::new(false),
            sequence: AtomicU32::new(0),
            active_slot: AtomicU8::new(0),
            pointers: [const { AtomicPtr::new(std::ptr::null_mut()) }; 2],
            lengths: [const { AtomicU32::new(0) }; 2],
            root: AtomicU8::new(60),
            gain_bits: AtomicU32::new(0),
            level_bits: AtomicU32::new(0x3f800000),
            oneshot: AtomicBool::new(true),
            attack_bits: AtomicU32::new(0),
            decay_bits: AtomicU32::new(0),
            sustain_bits: AtomicU32::new(0x3f800000),
            release_bits: AtomicU32::new(0),
            loop_start: AtomicU32::new(0),
            loop_end: AtomicU32::new(0),
            loop_fade: AtomicU32::new(0),
            sample_rate: AtomicU32::new(48_000),
            audio_gen: AtomicU32::new(0),
            slot_live: [const { AtomicBool::new(false) }; 2],
            retired_gen: [const { AtomicU32::new(0) }; 2],
            buffers: UnsafeCell::new([Vec::new(), Vec::new()]),
        }
    }

    pub fn note_on(&self, note: u8, velocity: u8) -> bool {
        self.push(CMD_ON, note, velocity)
    }

    pub fn note_off(&self, note: u8) {
        let _ = self.push(CMD_OFF, note, 0);
    }

    pub fn all_off(&self) {
        let _ = self.push(CMD_ALL_OFF, 0, 0);
    }

    /// Copy `pcm` into the idle slot and publish it. Call this off the audio thread.
    /// The returned params include the sustain loop for this prefix.
    pub fn publish(&self, pcm: &[f32], mut params: VoiceParams) -> VoiceParams {
        let spare = 1 - self.active_slot.load(Ordering::Acquire);
        self.wait_until_idle(spare);
        let frames = pcm.len().min(MAX_ZONE_FRAMES);
        let pcm = &pcm[..frames];
        params.install_loop(pcm);
        // SAFETY: `spare` is not the published slot, and `wait_until_idle` has
        // observed a callback boundary since it was last published. The audio
        // callback only reads the published slot.
        let buffer = unsafe { &mut (*self.buffers.get())[spare as usize] };
        buffer.clear();
        buffer.extend_from_slice(pcm);
        let pointer = buffer.as_mut_ptr();
        let length = buffer.len() as u32;
        self.sequence.fetch_add(1, Ordering::Release);
        self.pointers[spare as usize].store(pointer, Ordering::Release);
        self.lengths[spare as usize].store(length, Ordering::Release);
        self.root.store(params.root, Ordering::Relaxed);
        self.gain_bits.store(params.gain.to_bits(), Ordering::Relaxed);
        self.level_bits.store(params.level.to_bits(), Ordering::Relaxed);
        self.oneshot.store(params.oneshot, Ordering::Relaxed);
        self.attack_bits.store(params.attack.to_bits(), Ordering::Relaxed);
        self.decay_bits.store(params.decay.to_bits(), Ordering::Relaxed);
        self.sustain_bits
            .store(params.sustain.to_bits(), Ordering::Relaxed);
        self.release_bits
            .store(params.release.to_bits(), Ordering::Relaxed);
        self.loop_start.store(params.loop_start, Ordering::Relaxed);
        self.loop_end.store(params.loop_end, Ordering::Relaxed);
        self.loop_fade.store(params.loop_fade, Ordering::Relaxed);
        self.sample_rate.store(params.sample_rate, Ordering::Relaxed);
        self.active_slot.store(spare, Ordering::Release);
        self.slot_live[spare as usize].store(true, Ordering::Release);
        let generation = self.audio_gen.load(Ordering::Acquire);
        let previous = 1 - spare;
        if self.slot_live[previous as usize].load(Ordering::Acquire) {
            self.retired_gen[previous as usize].store(generation, Ordering::Release);
        }
        self.sequence.fetch_add(1, Ordering::Release);
        params
    }

    /// Mix the active voices into `out`. Does not allocate.
    pub fn render(&self, out_rate: u32, out: &mut [f32]) {
        if self
            .busy
            .compare_exchange(false, true, Ordering::AcqRel, Ordering::Acquire)
            .is_err()
        {
            return;
        }
        self.drain();
        if let Some((pointer, length, params)) = self.snapshot() {
            // SAFETY: voice state is touched only while `busy` is set, and a
            // re-entrant callback returns above. `pointer` addresses the
            // published slot, which `publish` will not overwrite until a later
            // audio generation retires it.
            let pcm = unsafe { std::slice::from_raw_parts(pointer, length) };
            let voices = unsafe { &mut *self.voices.get() };
            for voice in voices.iter_mut() {
                render_voice(pcm, &params, voice, out_rate, out);
            }
        }
        self.audio_gen.fetch_add(1, Ordering::Release);
        self.busy.store(false, Ordering::Release);
    }

    fn push(&self, kind: u32, note: u8, velocity: u8) -> bool {
        let write = self.write.load(Ordering::Relaxed);
        let next = (write + 1) % QUEUE;
        if next == self.read.load(Ordering::Acquire) {
            return false;
        }
        let packed = (kind << 16) | (u32::from(note) << 8) | u32::from(velocity);
        self.commands[write].store(packed, Ordering::Release);
        self.write.store(next, Ordering::Release);
        true
    }

    fn drain(&self) {
        // SAFETY: same exclusive-render contract as `render`.
        let voices = unsafe { &mut *self.voices.get() };
        loop {
            let read = self.read.load(Ordering::Relaxed);
            if read == self.write.load(Ordering::Acquire) {
                break;
            }
            let packed = self.commands[read].load(Ordering::Acquire);
            self.read.store((read + 1) % QUEUE, Ordering::Release);
            let kind = packed >> 16;
            let note = ((packed >> 8) & 0xff) as u8;
            let velocity = (packed & 0xff) as u8;
            match kind {
                CMD_ON => self.start(voices, note, velocity),
                CMD_OFF => {
                    for voice in voices.iter_mut() {
                        if voice.active && voice.note == note && voice.release_at == u32::MAX {
                            voice.release_at = voice.elapsed;
                        }
                    }
                }
                CMD_ALL_OFF => {
                    for voice in voices.iter_mut() {
                        voice.active = false;
                    }
                }
                _ => {}
            }
        }
    }

    fn start(&self, voices: &mut [VoiceState; VOICES], note: u8, velocity: u8) {
        if velocity == 0 {
            return;
        }
        let slot = voices
            .iter()
            .position(|voice| !voice.active)
            .unwrap_or_else(|| {
                voices
                    .iter()
                    .enumerate()
                    .min_by_key(|(_, voice)| voice.age)
                    .map(|(index, _)| index)
                    .unwrap_or(0)
            });
        let age = self.age.fetch_add(1, Ordering::Relaxed);
        voices[slot] = VoiceState {
            active: true,
            note,
            velocity,
            pos: 0.0,
            elapsed: 0,
            release_at: u32::MAX,
            age,
            wrapped: false,
        };
    }

    fn snapshot(&self) -> Option<(*const f32, usize, VoiceParams)> {
        for _ in 0..8 {
            let start = self.sequence.load(Ordering::Acquire);
            if start & 1 == 1 {
                continue;
            }
            let slot = self.active_slot.load(Ordering::Acquire) as usize;
            let pointer = self.pointers[slot].load(Ordering::Acquire);
            let length = self.lengths[slot].load(Ordering::Acquire) as usize;
            let params = VoiceParams {
                root: self.root.load(Ordering::Relaxed),
                gain: f32::from_bits(self.gain_bits.load(Ordering::Relaxed)),
                level: f32::from_bits(self.level_bits.load(Ordering::Relaxed)),
                oneshot: self.oneshot.load(Ordering::Relaxed),
                attack: f32::from_bits(self.attack_bits.load(Ordering::Relaxed)),
                decay: f32::from_bits(self.decay_bits.load(Ordering::Relaxed)),
                sustain: f32::from_bits(self.sustain_bits.load(Ordering::Relaxed)),
                release: f32::from_bits(self.release_bits.load(Ordering::Relaxed)),
                sample_rate: self.sample_rate.load(Ordering::Relaxed),
                loop_start: self.loop_start.load(Ordering::Relaxed),
                loop_end: self.loop_end.load(Ordering::Relaxed),
                loop_fade: self.loop_fade.load(Ordering::Relaxed),
            };
            let end = self.sequence.load(Ordering::Acquire);
            if start == end && !pointer.is_null() && length > 1 {
                return Some((pointer, length, params));
            }
        }
        None
    }

    fn wait_until_idle(&self, spare: u8) {
        if !self.slot_live[spare as usize].load(Ordering::Acquire) {
            return;
        }
        let retired = self.retired_gen[spare as usize].load(Ordering::Acquire);
        let start = Instant::now();
        while self.audio_gen.load(Ordering::Acquire) <= retired {
            if start.elapsed() > Duration::from_millis(50) {
                break;
            }
            thread::sleep(Duration::from_millis(1));
        }
    }
}

// SAFETY: `render` is the only reader of voice state and of the published PCM
// slot. `publish` writes the other slot, and only after `wait_until_idle`.
// The command queue is single-producer (the UI callbacks) and single-consumer
// (`render`). A re-entrant `render` returns without touching that state.
unsafe impl Sync for AudioBridge {}

#[cfg(test)]
mod tests {
    use super::*;

    fn tone(frames: usize, value: f32) -> Vec<f32> {
        vec![value; frames]
    }

    fn params(oneshot: bool) -> VoiceParams {
        VoiceParams {
            root: 60,
            gain: 1.0,
            level: 1.0,
            oneshot,
            attack: 0.0,
            decay: 0.0,
            sustain: 1.0,
            release: 0.0,
            sample_rate: 48_000,
            loop_start: 0,
            loop_end: 0,
            loop_fade: 0,
        }
    }

    fn rms(samples: &[f32]) -> f32 {
        if samples.is_empty() {
            return 0.0;
        }
        let acc = samples.iter().map(|sample| sample * sample).sum::<f32>();
        (acc / samples.len() as f32).sqrt()
    }

    fn tone_then_silence() -> Vec<f32> {
        let mut pcm = Vec::with_capacity(14_400);
        for i in 0..4_800 {
            let cycle = i as f32 * 440.0 * std::f32::consts::TAU / 48_000.0;
            pcm.push(cycle.sin() * 0.5);
        }
        pcm.extend(std::iter::repeat(0.0).take(9_600));
        pcm
    }

    fn held(note: u8) -> VoiceState {
        let mut voice = VoiceState::idle();
        voice.active = true;
        voice.note = note;
        voice.velocity = 127;
        voice.release_at = u32::MAX;
        voice
    }

    #[test]
    fn root_note_copies_the_sample_scale() {
        let mut voice = VoiceState::idle();
        voice.active = true;
        voice.note = 60;
        voice.velocity = 127;
        voice.release_at = u32::MAX;
        let pcm = tone(8, 0.25);
        let mut out = [0.0; 4];
        render_voice(&pcm, &params(true), &mut voice, 48_000, &mut out);
        assert!((out[0] - 0.25).abs() < 1e-5);
    }

    #[test]
    fn bridge_plays_a_published_note() {
        let bridge = AudioBridge::new();
        bridge.publish(&tone(2000, 0.5), params(true));
        assert!(bridge.note_on(60, 100));
        let mut out = vec![0.0; 64];
        bridge.render(48_000, &mut out);
        assert!(out.iter().any(|sample| sample.abs() > 0.01));
    }

    #[test]
    fn one_shot_ignores_note_off() {
        let bridge = AudioBridge::new();
        bridge.publish(&tone(2000, 0.5), params(true));
        bridge.note_on(60, 127);
        bridge.note_off(60);
        let mut out = vec![0.0; 32];
        bridge.render(48_000, &mut out);
        assert!(out.iter().any(|sample| sample.abs() > 0.01));
    }

    #[test]
    fn held_note_loops_through_the_silent_tail() {
        let pcm = tone_then_silence();
        let mut params = params(true);
        params.install_loop(&pcm);
        assert!(
            params.loop_end > 1_000 && params.loop_end < 7_000,
            "loop_end {}",
            params.loop_end
        );
        let mut voice = held(60);
        let mut out = vec![0.0; 24_000];
        render_voice(&pcm, &params, &mut voice, 48_000, &mut out);
        let late = rms(&out[18_000..]);
        assert!(late > 0.05, "late rms {late}");
        assert!(voice.wrapped);
    }

    #[test]
    fn released_one_shot_does_not_restart() {
        let pcm = tone_then_silence();
        let mut params = params(true);
        params.install_loop(&pcm);
        let mut voice = held(60);
        voice.release_at = 0;
        let mut out = vec![0.0; 20_000];
        render_voice(&pcm, &params, &mut voice, 48_000, &mut out);
        let after = rms(&out[14_400..]);
        assert!(after < 0.01, "after rms {after}");
        assert!(!voice.active);
    }
}
