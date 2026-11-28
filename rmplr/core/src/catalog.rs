//! Bank order, category random, and name-derived Sets.
//!
//! Role and family come from the patch id. A shared name is not a claim that
//! the parts are in the same key.

use std::collections::{BTreeMap, BTreeSet};

pub const ROLES: [&str; 4] = ["synth", "bass", "chord", "lead"];

const CATEGORIES: [&str; 30] = [
    "acoustic_note",
    "ambience",
    "bass",
    "blip_blop",
    "bowed_strings",
    "brass",
    "buzz",
    "chord",
    "click",
    "crackle",
    "glitch",
    "guitar",
    "impact",
    "keys",
    "lick",
    "mallet",
    "noise",
    "organ",
    "piano_keys",
    "sfx",
    "scratch",
    "sound_effects",
    "splice_one_shots",
    "stab_hit",
    "sweep_swell",
    "synth_lead",
    "synth_misc",
    "synth_note",
    "vocal",
    "bb_drums",
];

const STOP: [&str; 66] = [
    "c", "d", "e", "f", "g", "a", "b", "am", "bm", "cm", "dm", "em", "fm", "gm", "ab", "bb", "db",
    "eb", "gb", "fsharp", "major", "minor", "m", "sus", "prsm", "msv", "mnrk", "ds", "ps", "os",
    "vc3", "note", "synth", "bass", "chord", "lead", "lick", "keys", "pad", "guitar", "piano",
    "rhodes", "organ", "arp", "brass", "pluck", "string", "strings", "drums", "vocal", "vox",
    "stab", "hit", "epiano", "acoustic", "ambient", "misc", "sfx", "melody", "one", "shots",
    "one_shots", "the", "of", "in", "with",
];

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SetParts {
    pub synth: Vec<String>,
    pub bass: Vec<String>,
    pub chord: Vec<String>,
    pub lead: Vec<String>,
}

impl SetParts {
    fn role(&self, role: &str) -> &[String] {
        match role {
            "synth" => &self.synth,
            "bass" => &self.bass,
            "chord" => &self.chord,
            "lead" => &self.lead,
            _ => &[],
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SetCandidate {
    pub family: String,
    pub filled_roles: usize,
    pub parts: SetParts,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SetChoice {
    pub family: String,
    pub parts: BTreeMap<String, Option<String>>,
    /// Name matching does not establish a shared key or tempo.
    pub harmonic_verified: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CatalogError {
    pub message: String,
}

impl CatalogError {
    fn new(message: impl Into<String>) -> Self {
        Self {
            message: message.into(),
        }
    }
}

pub fn role_of(patch_id: &str) -> Option<&'static str> {
    let name = patch_id.to_ascii_lowercase();
    if name.starts_with("chord_")
        || name.starts_with("synth_misc_chord_")
        || name.starts_with("piano_keys_chord")
    {
        return Some("chord");
    }
    if name.starts_with("bass_") || name.starts_with("synth_note_bass_") {
        return Some("bass");
    }
    if name.starts_with("synth_lead_")
        || name.starts_with("synth_note_lead_")
        || name.starts_with("acoustic_note_guitar_")
        || name.starts_with("acoustic_note_flute_")
    {
        return Some("lead");
    }
    if name.starts_with("synth_note_synth_")
        || name.starts_with("synth_note_pad_")
        || name.starts_with("synth_note_organ_")
        || name.starts_with("keys_keys_")
        || name.starts_with("keys_piano_")
        || name.starts_with("organ_")
    {
        return Some("synth");
    }
    None
}

pub fn family_of(patch_id: &str) -> Option<String> {
    let mut rest = patch_id.to_ascii_lowercase();
    let mut categories: Vec<&str> = CATEGORIES.to_vec();
    categories.sort_by_key(|category| std::cmp::Reverse(category.len()));
    for prefix in categories {
        let marker = format!("{prefix}_");
        if let Some(stripped) = rest.strip_prefix(&marker) {
            rest = stripped.to_string();
            break;
        }
    }
    if let Some(index) = rest.rfind('_') {
        let suffix = &rest[index + 1..];
        if !suffix.is_empty() && suffix.bytes().all(|byte| byte.is_ascii_digit()) {
            rest.truncate(index);
        }
    }
    let tokens: Vec<&str> = rest
        .split('_')
        .filter(|token| {
            !token.is_empty()
                && !token.bytes().all(|byte| byte.is_ascii_digit())
                && !STOP.contains(token)
                && !is_bpm(token)
        })
        .collect();
    tokens.last().map(|token| (*token).to_string())
}

fn is_bpm(token: &str) -> bool {
    let body = token.strip_suffix("bpm").unwrap_or(token);
    !body.is_empty() && body.bytes().all(|byte| byte.is_ascii_digit()) && token.ends_with("bpm")
}

/// Uniform choice among ids. `category` keeps ids that start with `{category}_`.
pub fn select_patch(
    ids: &[String],
    category: Option<&str>,
    exclude: &BTreeSet<String>,
    pick: usize,
) -> Result<String, CatalogError> {
    let options: Vec<&String> = ids
        .iter()
        .filter(|id| {
            category.is_none_or(|prefix| id.starts_with(&format!("{prefix}_")))
                && !exclude.contains(*id)
        })
        .collect();
    if options.is_empty() {
        return Err(CatalogError::new("no eligible patches"));
    }
    Ok(options[pick % options.len()].clone())
}

pub fn build_sets(ids: &[String]) -> Vec<SetCandidate> {
    let mut families: BTreeMap<String, SetParts> = BTreeMap::new();
    for id in ids {
        let Some(role) = role_of(id) else {
            continue;
        };
        let Some(family) = family_of(id) else {
            continue;
        };
        let entry = families.entry(family).or_insert_with(|| SetParts {
            synth: Vec::new(),
            bass: Vec::new(),
            chord: Vec::new(),
            lead: Vec::new(),
        });
        let list = match role {
            "synth" => &mut entry.synth,
            "bass" => &mut entry.bass,
            "chord" => &mut entry.chord,
            "lead" => &mut entry.lead,
            _ => continue,
        };
        list.push(id.clone());
    }
    let mut sets = Vec::new();
    for (family, parts) in families {
        let filled = ROLES
            .iter()
            .filter(|role| !parts.role(role).is_empty())
            .count();
        if filled >= 2 {
            sets.push(SetCandidate {
                family,
                filled_roles: filled,
                parts,
            });
        }
    }
    sets.sort_by(|left, right| right.filled_roles.cmp(&left.filled_roles).then(left.family.cmp(&right.family)));
    sets
}

pub fn generate_set(
    candidates: &[SetCandidate],
    family: Option<&str>,
    pick: usize,
    locked: &BTreeMap<String, String>,
) -> Result<SetChoice, CatalogError> {
    let choices: Vec<&SetCandidate> = candidates
        .iter()
        .filter(|candidate| family.is_none_or(|name| candidate.family == name))
        .filter(|candidate| candidate.filled_roles >= 2)
        .collect();
    if choices.is_empty() {
        return Err(CatalogError::new("no candidate families"));
    }
    let chosen = choices[pick % choices.len()];
    let mut parts = BTreeMap::new();
    for role in ROLES {
        if let Some(locked_id) = locked.get(role) {
            if !chosen.parts.role(role).iter().any(|id| id == locked_id) {
                return Err(CatalogError::new(format!(
                    "locked {role} not present in {}",
                    chosen.family
                )));
            }
            parts.insert(role.to_string(), Some(locked_id.clone()));
        } else if chosen.parts.role(role).is_empty() {
            parts.insert(role.to_string(), None);
        } else {
            let pool = chosen.parts.role(role);
            let offset = pick.wrapping_add(parts.len().wrapping_mul(17));
            parts.insert(role.to_string(), Some(pool[offset % pool.len()].clone()));
        }
    }
    Ok(SetChoice {
        family: chosen.family.clone(),
        parts,
        harmonic_verified: false,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn category_filter_and_empty_pool() {
        let ids = vec!["bass_one".to_string(), "synth_two".to_string()];
        assert_eq!(
            select_patch(&ids, Some("bass"), &BTreeSet::new(), 0).unwrap(),
            "bass_one"
        );
        let mut exclude = BTreeSet::new();
        exclude.insert("bass_one".to_string());
        assert!(select_patch(&ids, None, &exclude, 0).is_ok());
        exclude.insert("synth_two".to_string());
        assert!(select_patch(&ids, None, &exclude, 0).is_err());
    }

    #[test]
    fn set_keeps_a_lock_and_an_empty_role() {
        let candidates = vec![SetCandidate {
            family: "f".to_string(),
            filled_roles: 2,
            parts: SetParts {
                synth: vec!["a".to_string()],
                bass: vec!["b".to_string()],
                chord: vec![],
                lead: vec![],
            },
        }];
        let choice = generate_set(&candidates, Some("f"), 0, &BTreeMap::new()).unwrap();
        assert_eq!(choice.parts["bass"].as_deref(), Some("b"));
        assert_eq!(choice.parts["chord"], None);
        assert!(!choice.harmonic_verified);
    }

    #[test]
    fn guitar_almostthere_is_a_lead_in_that_family() {
        assert_eq!(role_of("acoustic_note_guitar_almostthere"), Some("lead"));
        assert_eq!(
            family_of("acoustic_note_guitar_almostthere").as_deref(),
            Some("almostthere")
        );
    }
}
