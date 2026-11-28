use std::collections::BTreeSet;
use std::path::PathBuf;

use rmplr_core::{build_sets, load_patch, read_bank, AudioBridge, VoiceParams};

fn sd_root() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../build/sd_root")
}

#[test]
fn staged_bank_lists_1718_and_the_four_families() {
    let root = sd_root();
    let bank_path = root.join("patches/bank.txt");
    if !bank_path.is_file() {
        return;
    }
    let bank = read_bank(&std::fs::read_to_string(bank_path).unwrap());
    assert_eq!(bank.len(), 1718);
    assert_eq!(BTreeSet::from_iter(bank.iter().cloned()).len(), 1718);
    let complete: Vec<_> = build_sets(&bank)
        .into_iter()
        .filter(|set| set.filled_roles == 4)
        .map(|set| set.family)
        .collect();
    for family in ["almostthere", "clouds", "kings", "tumblingdown"] {
        assert!(complete.iter().any(|name| name == family), "{family}");
    }
}

#[test]
fn almostthere_plays_from_the_staged_wav() {
    let root = sd_root();
    if !root.join("patches/bank.txt").is_file() {
        return;
    }
    let (patch, buffers) = load_patch(&root, "acoustic_note_guitar_almostthere").unwrap();
    assert_eq!(patch.name, "Guitar AlmostThere");
    assert!(patch.oneshot);
    let params = VoiceParams::from_patch(&patch, 60).unwrap();
    let bridge = AudioBridge::new();
    bridge.publish(&buffers[0], params);
    assert!(bridge.note_on(60, 110));
    let mut output = vec![0.0; 4_800];
    bridge.render(48_000, &mut output);
    let peak = output.iter().fold(0.0_f32, |peak, sample| peak.max(sample.abs()));
    assert!(peak > 0.01, "peak {peak}");
    assert!(peak <= 1.0, "peak {peak}");
    // The file goes quiet well before it ends. A held pad must still be
    // sounding after that, because the loud body loops.
    let mut held = vec![0.0; 48_000 * 2];
    bridge.render(48_000, &mut held);
    let late = &held[48_000 * 14 / 10..48_000 * 19 / 10];
    let acc = late.iter().map(|sample| sample * sample).sum::<f32>();
    let rms = (acc / late.len() as f32).sqrt();
    assert!(rms > 0.01, "sustain rms {rms}");
}
