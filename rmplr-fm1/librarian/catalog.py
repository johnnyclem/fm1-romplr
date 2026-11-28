"""Role and family rules copied from rmplr/core/src/catalog.rs.

A shared family name is not a claim that the parts share a key or a tempo.
"""
from __future__ import annotations

CATEGORIES = (
    'splice_one_shots',
    'acoustic_note', 'bowed_strings', 'sound_effects',
    'sweep_swell',
    'piano_keys', 'synth_lead', 'synth_misc', 'synth_note',
    'blip_blop',
    'ambience', 'stab_hit', 'bb_drums',
    'crackle', 'scratch',
    'glitch', 'guitar', 'impact', 'mallet',
    'brass', 'chord', 'click', 'noise', 'organ', 'vocal',
    'bass', 'buzz', 'keys', 'lick',
    'sfx',
)

STOP = {
    'c', 'd', 'e', 'f', 'g', 'a', 'b', 'am', 'bm', 'cm', 'dm', 'em', 'fm', 'gm',
    'ab', 'bb', 'db', 'eb', 'gb', 'fsharp', 'major', 'minor', 'm', 'sus', 'prsm',
    'msv', 'mnrk', 'ds', 'ps', 'os', 'vc3', 'note', 'synth', 'bass', 'chord',
    'lead', 'lick', 'keys', 'pad', 'guitar', 'piano', 'rhodes', 'organ', 'arp',
    'brass', 'pluck', 'string', 'strings', 'drums', 'vocal', 'vox', 'stab', 'hit',
    'epiano', 'acoustic', 'ambient', 'misc', 'sfx', 'melody', 'one', 'shots',
    'one_shots', 'the', 'of', 'in', 'with',
}

ROLES = ('synth', 'bass', 'chord', 'lead')


def _is_bpm(token: str) -> bool:
    if len(token) < 4 or not token.endswith('bpm'):
        return False
    return token[:-3].isdigit()


def role_of(patch_id: str) -> str:
    name = patch_id.lower()
    if name.startswith(('chord_', 'synth_misc_chord_', 'piano_keys_chord')):
        return 'chord'
    if name.startswith(('bass_', 'synth_note_bass_')):
        return 'bass'
    if name.startswith(('synth_lead_', 'synth_note_lead_', 'acoustic_note_guitar_', 'acoustic_note_flute_')):
        return 'lead'
    if name.startswith(('synth_note_synth_', 'synth_note_pad_', 'synth_note_organ_',
                        'keys_keys_', 'keys_piano_', 'organ_')):
        return 'synth'
    return ''


def category_of(patch_id: str) -> str:
    name = patch_id.lower()
    for prefix in CATEGORIES:
        if name.startswith(prefix + '_'):
            return prefix
    return ''


def family_of(patch_id: str) -> str:
    rest = patch_id.lower()
    for prefix in CATEGORIES:
        marker = prefix + '_'
        if rest.startswith(marker):
            rest = rest[len(marker):]
            break
    if '_' in rest:
        head, suffix = rest.rsplit('_', 1)
        if suffix.isdigit():
            rest = head
    last = ''
    for token in rest.split('_'):
        if token and not token.isdigit() and token not in STOP and not _is_bpm(token):
            last = token
    return last
