//! Patch text and PCM16 WAV loading. Paths must stay under `samples/`.

use std::fs::File;
use std::io::Read;
use std::path::{Path, PathBuf};

/// One key zone. `path` is relative to the card root and begins with `samples/`.
#[derive(Clone, Debug, PartialEq)]
pub struct Zone {
    pub root: u8,
    pub low: u8,
    pub high: u8,
    pub path: String,
    pub gain: f32,
}

/// One instrument definition.
#[derive(Clone, Debug, PartialEq)]
pub struct Patch {
    pub id: String,
    pub name: String,
    pub oneshot: bool,
    pub attack: f32,
    pub decay: f32,
    pub sustain: f32,
    pub release: f32,
    pub level: f32,
    pub zones: Vec<Zone>,
}

/// Why a patch or sample file was rejected.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ParseError {
    pub message: String,
}

impl ParseError {
    fn new(message: impl Into<String>) -> Self {
        Self {
            message: message.into(),
        }
    }
}

impl std::fmt::Display for ParseError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str(&self.message)
    }
}

impl std::error::Error for ParseError {}

/// Parse a `patch.txt` body. The final ZONE field is linear gain.
pub fn parse_patch(patch_id: &str, content: &str) -> Result<Patch, ParseError> {
    let mut name = patch_id.to_string();
    let mut oneshot = false;
    let mut attack = 0.0;
    let mut decay = 0.0;
    let mut sustain = 1.0;
    let mut release = 0.0;
    let mut level = 1.0;
    let mut zones = Vec::new();
    for (index, raw) in content.lines().enumerate() {
        let line_no = index + 1;
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let (key, rest) = line.split_once(' ').unwrap_or((line, ""));
        if key == "ZONE" {
            let mut parts = rest.split_whitespace();
            let root = parts.next();
            let low = parts.next();
            let high = parts.next();
            let path = parts.next();
            let gain = parts.next();
            if parts.next().is_some() {
                return Err(ParseError::new(format!(
                    "{patch_id}:{line_no}: expected ZONE root low high path gain"
                )));
            }
            let (Some(root), Some(low), Some(high), Some(path), Some(gain)) =
                (root, low, high, path, gain)
            else {
                return Err(ParseError::new(format!(
                    "{patch_id}:{line_no}: expected ZONE root low high path gain"
                )));
            };
            let root: u8 = root.parse().map_err(|_| {
                ParseError::new(format!("{patch_id}:{line_no}: invalid range"))
            })?;
            let low: u8 = low.parse().map_err(|_| {
                ParseError::new(format!("{patch_id}:{line_no}: invalid range"))
            })?;
            let high: u8 = high.parse().map_err(|_| {
                ParseError::new(format!("{patch_id}:{line_no}: invalid range"))
            })?;
            let gain: f32 = gain.parse().map_err(|_| {
                ParseError::new(format!("{patch_id}:{line_no}: invalid gain"))
            })?;
            if low > root || root > high {
                return Err(ParseError::new(format!(
                    "{patch_id}:{line_no}: invalid range"
                )));
            }
            if !path.starts_with("samples/")
                || path.split('/').any(|part| part.is_empty() || part == "..")
            {
                return Err(ParseError::new(format!(
                    "{patch_id}:{line_no}: unsafe sample path"
                )));
            }
            zones.push(Zone {
                root,
                low,
                high,
                path: path.to_string(),
                gain,
            });
        } else {
            match key {
                "NAME" => name = rest.to_string(),
                "ONESHOT" => oneshot = rest == "1",
                "ATTACK" => attack = parse_unit(patch_id, line_no, rest)?,
                "DECAY" => decay = parse_unit(patch_id, line_no, rest)?,
                "SUSTAIN" => sustain = parse_unit(patch_id, line_no, rest)?,
                "RELEASE" => release = parse_unit(patch_id, line_no, rest)?,
                "LEVEL" => level = parse_unit(patch_id, line_no, rest)?,
                _ => {}
            }
        }
    }
    if zones.is_empty() {
        return Err(ParseError::new(format!("{patch_id}: no zones")));
    }
    Ok(Patch {
        id: patch_id.to_string(),
        name,
        oneshot,
        attack,
        decay,
        sustain,
        release,
        level,
        zones,
    })
}

fn parse_unit(id: &str, line: usize, text: &str) -> Result<f32, ParseError> {
    text.parse()
        .map_err(|_| ParseError::new(format!("{id}:{line}: expected a number")))
}

/// Bank display order, comments and blank lines removed.
pub fn read_bank(text: &str) -> Vec<String> {
    text.lines()
        .map(str::trim)
        .filter(|line| !line.is_empty() && !line.starts_with('#'))
        .map(ToString::to_string)
        .collect()
}

/// Mono 16-bit PCM at 48 kHz, scaled to -1..1.
pub fn read_mono_pcm16(path: &Path) -> Result<Vec<f32>, ParseError> {
    let mut file = File::open(path).map_err(|err| {
        ParseError::new(format!("cannot open {}: {err}", path.display()))
    })?;
    let mut bytes = Vec::new();
    file.read_to_end(&mut bytes)
        .map_err(|err| ParseError::new(format!("cannot read {}: {err}", path.display())))?;
    decode_mono_pcm16(&bytes)
}

pub fn decode_mono_pcm16(bytes: &[u8]) -> Result<Vec<f32>, ParseError> {
    if bytes.len() < 44 || &bytes[0..4] != b"RIFF" || &bytes[8..12] != b"WAVE" {
        return Err(ParseError::new("not a PCM WAV"));
    }
    let mut offset = 12;
    let mut format = None;
    let mut data = None;
    while offset + 8 <= bytes.len() {
        let id = &bytes[offset..offset + 4];
        let size = u32::from_le_bytes(bytes[offset + 4..offset + 8].try_into().unwrap()) as usize;
        let start = offset + 8;
        let end = start.saturating_add(size).min(bytes.len());
        if id == b"fmt " && end >= start + 16 {
            format = Some(&bytes[start..end]);
        } else if id == b"data" {
            data = Some(&bytes[start..end]);
        }
        offset = start + size + (size & 1);
    }
    let Some(fmt) = format else {
        return Err(ParseError::new("WAV is missing fmt"));
    };
    let Some(data) = data else {
        return Err(ParseError::new("WAV is missing data"));
    };
    let audio_format = u16::from_le_bytes(fmt[0..2].try_into().unwrap());
    let channels = u16::from_le_bytes(fmt[2..4].try_into().unwrap());
    let rate = u32::from_le_bytes(fmt[4..8].try_into().unwrap());
    let bits = u16::from_le_bytes(fmt[14..16].try_into().unwrap());
    if audio_format != 1 || channels != 1 || rate != 48_000 || bits != 16 {
        return Err(ParseError::new(format!(
            "incompatible WAV: expected mono PCM16 48kHz, got format {audio_format} ch {channels} rate {rate} bits {bits}"
        )));
    }
    let mut samples = Vec::with_capacity(data.len() / 2);
    for chunk in data.chunks_exact(2) {
        let sample = i16::from_le_bytes([chunk[0], chunk[1]]);
        samples.push(f32::from(sample) / 32768.0);
    }
    Ok(samples)
}

/// Load `patches/<id>/patch.txt` and the PCM for every zone.
pub fn load_patch(root: &Path, patch_id: &str) -> Result<(Patch, Vec<Vec<f32>>), ParseError> {
    if patch_id.contains('/') || patch_id.contains("..") {
        return Err(ParseError::new("unsafe patch id"));
    }
    let text = std::fs::read_to_string(root.join("patches").join(patch_id).join("patch.txt"))
        .map_err(|err| ParseError::new(format!("cannot read {patch_id}: {err}")))?;
    let patch = parse_patch(patch_id, &text)?;
    let mut buffers = Vec::with_capacity(patch.zones.len());
    for zone in &patch.zones {
        buffers.push(read_mono_pcm16(&root.join(PathBuf::from(&zone.path)))?);
    }
    Ok((patch, buffers))
}

/// First zone that contains `note`, if any.
pub fn zone_for(patch: &Patch, note: u8) -> Option<&Zone> {
    patch
        .zones
        .iter()
        .find(|zone| zone.low <= note && note <= zone.high)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_a_one_shot_and_rejects_escape() {
        let patch = parse_patch(
            "x",
            "NAME Guitar\nONESHOT 1\nATTACK 0.01\nZONE 60 0 127 samples/x.wav 1.0\n",
        )
        .unwrap();
        assert_eq!(patch.name, "Guitar");
        assert!(patch.oneshot);
        assert_eq!(patch.zones[0].root, 60);
        let err = parse_patch("x", "ZONE 60 0 127 samples/../secret.wav 1\n").unwrap_err();
        assert!(err.message.contains("unsafe"));
    }
}
