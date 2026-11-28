//! RmPLR as an instrument mode inside the stock MPC Sample app.
//!
//! SHIFT+PLUS enters and leaves the mode. While the mode is off, every pad,
//! note, and encoder event is forwarded and the audio callback adds silence.
//! While it is on, a pad is played here and consumed. The stock pad handler
//! is not called: it starts the pad sample and the sequencer inline, and that
//! held the audio block so each hit and retrigger sounded late. The mode never
//! writes `MPC-Sample/Projects`.

use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::{Condvar, Mutex};
use std::time::{SystemTime, UNIX_EPOCH};

use mpc_sample_sdk::{
    AudioHooks, ButtonEvent, EncoderEvent, Flow, Mod, NoteEvent, PadAction, PadEvent, PaintEvent,
};
use rmplr_core::{
    build_sets, generate_set, load_patch, note_route, on_button, pad_note,
    pad_route, pick_library_mount, read_bank, select_patch, velocity_byte, write_take, AudioBridge,
    ButtonEffect, ButtonLatch, CaptureLog, MidiEvent, NoteRoute, PadRoute, VoiceParams, VOICES,
};

static BRIDGE: AudioBridge = AudioBridge::new();
static MODE: AtomicBool = AtomicBool::new(false);
static READY: AtomicBool = AtomicBool::new(false);
static STARTED: AtomicBool = AtomicBool::new(false);
static PICK: AtomicU32 = AtomicU32::new(1);
static BANK: Mutex<Vec<String>> = Mutex::new(Vec::new());
static ROOT: Mutex<Option<PathBuf>> = Mutex::new(None);
static LOADED: Mutex<String> = Mutex::new(String::new());
static REQUEST: Mutex<Option<String>> = Mutex::new(None);
static WAKE: Condvar = Condvar::new();
static CAPTURE: CaptureLog = CaptureLog::new();
static SAMPLE: Mutex<Option<(Vec<f32>, VoiceParams)>> = Mutex::new(None);
static SET_LINE: Mutex<String> = Mutex::new(String::new());

const FIRST_PATCH: &str = "acoustic_note_guitar_almostthere";

fn append_log(path: &Path, line: &str) {
    use std::io::Write;
    if let Ok(mut file) = std::fs::OpenOptions::new().create(true).append(true).open(path) {
        let _ = file.write_all(line.as_bytes());
    }
}

/// Boot log for the first on-device run. The audio callback must not call this.
fn log_line(message: &str) {
    let line = format!("{message}\n");
    append_log(Path::new("/run/rmplr.log"), &line);
    if let Ok(root) = ROOT.try_lock() {
        if let Some(root) = root.as_ref() {
            append_log(&root.join("autorun/boot.log"), &line);
        }
    }
}

/// The boot script waits for this file. It is written only after the SDK has
/// accepted the firmware and called `on_start`. A missing file makes the
/// script remove the preload and restart the stock service.
fn mark_hooks() {
    let _ = std::fs::write("/run/rmplr.hooks", b"ok\n");
    log_line("hooks installed");
}

#[derive(Default)]
struct Rmplr {
    latch: ButtonLatch,
    index: usize,
}

impl Rmplr {
    fn request(&self, id: String) {
        if let Ok(mut request) = REQUEST.lock() {
            *request = Some(id);
        }
        WAKE.notify_one();
    }
}

impl Mod for Rmplr {
    fn on_start(&mut self) {
        mark_hooks();
        if STARTED.swap(true, Ordering::AcqRel) {
            return;
        }
        log_line("loader starting");
        let _ = std::thread::Builder::new().name("rmplr-load".to_string()).spawn(loader);
    }

    fn audio(&self) -> AudioHooks {
        AudioHooks {
            output: Some(mix_output),
            ..AudioHooks::default()
        }
    }

    fn on_button(&mut self, event: ButtonEvent) -> Flow {
        let effect = on_button(
            MODE.load(Ordering::Acquire),
            READY.load(Ordering::Acquire),
            event.shift,
            event.code,
            event.pressed,
            &mut self.latch,
        );
        match effect {
            ButtonEffect::Forward => Flow::Forward,
            ButtonEffect::Consume => Flow::Consume,
            ButtonEffect::ToggleMode => {
                let enabled = !MODE.load(Ordering::Acquire);
                MODE.store(enabled, Ordering::Release);
                if enabled {
                    CAPTURE.clear();
                    log_line("mode on");
                    if READY.load(Ordering::Acquire) {
                        mpc_sample_sdk::draw::show_toast("RmPLR on");
                    } else {
                        mpc_sample_sdk::draw::show_toast("RmPLR on — loading library");
                    }
                } else {
                    BRIDGE.all_off();
                    log_line("mode off");
                    mpc_sample_sdk::draw::show_toast("RmPLR off");
                }
                // SAFETY: this is the UI-thread button callback, and the SDK's
                // repaint uses the component recorded by the current paint hook.
                unsafe { mpc_sample_sdk::draw::repaint_painted() };
                Flow::Consume
            }
            ButtonEffect::RandomAll => {
                log_line("random");
                self.random(None);
                Flow::Consume
            }
            ButtonEffect::RerollSet => {
                log_line("reroll set");
                self.reroll_set();
                Flow::Consume
            }
            ButtonEffect::Capture => {
                log_line("capture");
                self.capture();
                Flow::Consume
            }
        }
    }

    fn on_encoder(&mut self, event: EncoderEvent) -> Flow {
        if !MODE.load(Ordering::Acquire) || !READY.load(Ordering::Acquire) || event.delta == 0 {
            return Flow::Forward;
        }
        let Ok(bank) = BANK.lock() else {
            return Flow::Forward;
        };
        if bank.is_empty() {
            return Flow::Forward;
        }
        let step = event.delta.signum();
        let len = bank.len() as i32;
        self.index = (self.index as i32 + step).rem_euclid(len) as usize;
        let id = bank[self.index].clone();
        drop(bank);
        self.request(id);
        // SAFETY: same UI-thread contract as the button repaint.
        unsafe { mpc_sample_sdk::draw::repaint_painted() };
        Flow::Consume
    }

    fn on_pad(&mut self, event: PadEvent) -> Flow {
        if pad_route(MODE.load(Ordering::Acquire), READY.load(Ordering::Acquire)) != PadRoute::Voice
        {
            return Flow::Forward;
        }
        let Some(note) = pad_note(event.pad) else {
            return Flow::Forward;
        };
        match event.action {
            PadAction::Press => {
                let velocity = velocity_byte(event.velocity);
                if velocity > 0 {
                    let _ = BRIDGE.note_on(note, velocity);
                    remember(note, velocity, true);
                }
            }
            PadAction::Release => {
                BRIDGE.note_off(note);
                remember(note, 0, false);
            }
        }
        Flow::Consume
    }

    fn on_note(&mut self, event: &mut NoteEvent<'_>) -> Flow {
        if note_route(
            MODE.load(Ordering::Acquire),
            READY.load(Ordering::Acquire),
            event.external,
        ) != NoteRoute::Voice
        {
            return Flow::Forward;
        }
        if event.note > 127 {
            return Flow::Forward;
        }
        if event.note_on {
            let velocity = velocity_byte(event.velocity);
            if velocity > 0 {
                let _ = BRIDGE.note_on(event.note, velocity);
                remember(event.note, velocity, true);
            }
        } else if event.note_off {
            BRIDGE.note_off(event.note);
            remember(event.note, 0, false);
        }
        Flow::Consume
    }

    fn on_paint(&mut self, graphics: &mut mpc_sample_sdk::draw::Graphics, _event: PaintEvent) {
        if !MODE.load(Ordering::Acquire) {
            return;
        }
        let name = LOADED.lock().map(|name| name.clone()).unwrap_or_default();
        let count = BANK.lock().map(|bank| bank.len()).unwrap_or(0);
        let set = SET_LINE.lock().map(|line| line.clone()).unwrap_or_default();
        let title = if name.is_empty() {
            "loading".to_string()
        } else if count == 0 {
            name
        } else {
            format!("{}  {}/{}", name, self.index + 1, count)
        };
        // SAFETY: `graphics` is the handle for the component the app is painting
        // on this UI thread, and it is not used after `on_paint` returns.
        unsafe {
            graphics.colour(0xee10_1014);
            graphics.rect(0, 0, 320, 46);
            graphics.colour(0xffff_cc00);
            graphics.text("RmPLR", 8, 4, 70, 14, 13.0);
            graphics.colour(0xff_ffff_ff);
            graphics.text(&title, 78, 4, 234, 14, 12.0);
            graphics.text(
                if set.is_empty() {
                    "SHIFT+PLUS exits   DATA random   SHIFT+MINUS set"
                } else {
                    set.as_str()
                },
                8,
                24,
                304,
                16,
                11.0,
            );
        }
    }
}

impl Rmplr {
    fn random(&mut self, category: Option<&str>) {
        let Ok(bank) = BANK.lock() else {
            return;
        };
        let pick = PICK.fetch_add(1, Ordering::Relaxed) as usize;
        let Ok(id) = select_patch(&bank, category, &std::collections::BTreeSet::new(), pick) else {
            return;
        };
        if let Some(index) = bank.iter().position(|entry| entry == &id) {
            self.index = index;
        }
        drop(bank);
        self.request(id);
        unsafe { mpc_sample_sdk::draw::repaint_painted() };
    }

    fn reroll_set(&mut self) {
        let Ok(bank) = BANK.lock() else {
            return;
        };
        let sets = build_sets(&bank);
        let pick = PICK.fetch_add(1, Ordering::Relaxed) as usize;
        let Ok(choice) = generate_set(&sets, None, pick, &std::collections::BTreeMap::new()) else {
            mpc_sample_sdk::draw::show_toast("RmPLR: no set");
            return;
        };
        let label = format!(
            "{}  s:{} b:{} c:{} l:{}",
            choice.family,
            short(choice.parts.get("synth")),
            short(choice.parts.get("bass")),
            short(choice.parts.get("chord")),
            short(choice.parts.get("lead")),
        );
        if let Ok(mut line) = SET_LINE.lock() {
            *line = label;
        }
        let play = choice
            .parts
            .get("lead")
            .and_then(Option::as_ref)
            .or_else(|| choice.parts.values().find_map(Option::as_ref))
            .cloned();
        if let Some(id) = play {
            if let Some(index) = bank.iter().position(|entry| entry == &id) {
                self.index = index;
            }
            drop(bank);
            self.request(id);
        }
        unsafe { mpc_sample_sdk::draw::repaint_painted() };
    }

    fn capture(&self) {
        let events = CAPTURE.snapshot();
        if events.is_empty() {
            mpc_sample_sdk::draw::show_toast("RmPLR: nothing captured");
            return;
        }
        let root = ROOT.lock().ok().and_then(|root| root.clone());
        let sample = SAMPLE.lock().ok().and_then(|sample| sample.clone());
        let Some(root) = root else {
            mpc_sample_sdk::draw::show_toast("RmPLR: card not found");
            return;
        };
        let Some((pcm, params)) = sample else {
            mpc_sample_sdk::draw::show_toast("RmPLR: no sample");
            return;
        };
        let stamp = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map(|duration| duration.as_secs())
            .unwrap_or(0);
        let directory = root.join("RmPLR-captures").join(stamp.to_string());
        let _ = std::thread::Builder::new()
            .name("rmplr-capture".to_string())
            .spawn(move || {
                let message = match write_take(&directory, &events, &pcm, &params, 120) {
                    Ok(()) => "RmPLR capture saved",
                    Err(_) => "RmPLR capture failed",
                };
                mpc_sample_sdk::draw::show_toast(message);
                unsafe { mpc_sample_sdk::draw::repaint_painted() };
            });
        mpc_sample_sdk::draw::show_toast("RmPLR capturing");
    }
}

fn short(part: Option<&Option<String>>) -> String {
    match part {
        Some(Some(id)) => id
            .rsplit('_')
            .next()
            .unwrap_or(id)
            .chars()
            .take(10)
            .collect(),
        _ => "—".to_string(),
    }
}

fn remember(note: u8, velocity: u8, note_on: bool) {
    let tick = tick_now();
    let _ = CAPTURE.push(MidiEvent {
        tick,
        note_on,
        channel: 0,
        note,
        velocity,
    });
}

fn tick_now() -> u32 {
    static ORIGIN: Mutex<Option<std::time::Instant>> = Mutex::new(None);
    let now = std::time::Instant::now();
    let mut origin = ORIGIN.lock().unwrap_or_else(|poison| poison.into_inner());
    let start = origin.get_or_insert(now);
    let seconds = now.saturating_duration_since(*start).as_secs_f64();
    (seconds * 120.0 / 60.0 * 480.0) as u32
}

fn mix_output(frames: &mut [i32], info: &mpc_sample_sdk::audio::OutputInfo) {
    if !MODE.load(Ordering::Acquire) {
        // Drain note-offs and advance the publish generation without mixing.
        let mut silent = [];
        BRIDGE.render(info.rate(), &mut silent);
        return;
    }
    let channels = info.channels();
    if channels == 0 || frames.len() < channels {
        return;
    }
    let total = frames.len() / channels;
    let mut done = 0;
    while done < total {
        let count = (total - done).min(256);
        let mut left = [0.0_f32; 256];
        let mut right = [0.0_f32; 256];
        BRIDGE.render(info.rate(), &mut left[..count]);
        right[..count].copy_from_slice(&left[..count]);
        let silence = [0.0_f32; 256];
        let mut planes: [&[f32]; 8] = [&silence[..count]; 8];
        planes[0] = &left[..count];
        if channels > 1 {
            planes[1] = &right[..count];
        }
        let start = done * channels;
        let end = start + count * channels;
        let _ = mpc_sample_sdk::audio::add_planes_i32(&mut frames[start..end], channels, &planes[..channels.min(8)]);
        done += count;
    }
}

fn loader() {
    let Some(root) = find_card() else {
        log_line("library not found");
        if let Ok(mut name) = LOADED.lock() {
            *name = "library not found".to_string();
        }
        return;
    };
    if let Ok(mut slot) = ROOT.lock() {
        *slot = Some(root.clone());
    }
    log_line(&format!("card {}", root.display()));
    if let Ok(text) = std::fs::read_to_string(root.join("patches/bank.txt")) {
        if let Ok(mut bank) = BANK.lock() {
            *bank = read_bank(&text);
            log_line(&format!("bank {}", bank.len()));
        }
    }
    load_id(&root, FIRST_PATCH);
    loop {
        let id = {
            let Ok(mut request) = REQUEST.lock() else {
                break;
            };
            if request.is_none() {
                let Ok(guard) = WAKE.wait(request) else {
                    break;
                };
                request = guard;
            }
            request.take()
        };
        if let Some(id) = id {
            load_id(&root, &id);
        }
    }
}

fn load_id(root: &Path, id: &str) {
    match load_patch(root, id) {
        Ok((patch, buffers)) => {
            if let (Some(pcm), Some(params)) = (buffers.first(), VoiceParams::from_patch(&patch, 60))
            {
                let params = BRIDGE.publish(pcm, params);
                if let Ok(mut sample) = SAMPLE.lock() {
                    *sample = Some((pcm.clone(), params));
                }
                READY.store(true, Ordering::Release);
                if let Ok(mut name) = LOADED.lock() {
                    *name = patch.name.clone();
                }
                log_line(&format!("load {id} ok {}", patch.name));
            } else {
                log_line(&format!("load {id} has no zone for note 60"));
            }
        }
        Err(_) => {
            log_line(&format!("load {id} failed"));
            if let Ok(mut name) = LOADED.lock() {
                *name = format!("cannot load {id}");
            }
        }
    }
}

fn find_card() -> Option<PathBuf> {
    let mounts = std::fs::read_to_string("/proc/mounts").unwrap_or_default();
    if let Some(point) = pick_library_mount(&mounts, |point| {
        Path::new(point).join("patches/bank.txt").is_file()
    }) {
        return Some(PathBuf::from(point));
    }
    for candidate in ["/media/MPC SAMPLE", "/sdcard", "/mnt/sdcard"] {
        let path = PathBuf::from(candidate);
        if path.join("patches/bank.txt").is_file() {
            return Some(path);
        }
    }
    let media = std::fs::read_dir("/media").ok()?;
    for entry in media.flatten() {
        let path = entry.path();
        if path.join("patches/bank.txt").is_file() {
            return Some(path);
        }
    }
    None
}

mpc_sample_sdk::export_mod!(Rmplr);

/// The first playback target, and the voice count the callback is built for.
pub const PLAYBACK_PATCH: &str = FIRST_PATCH;
pub const PLAYBACK_VOICES: usize = VOICES;
