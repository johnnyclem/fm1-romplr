#include "categories.h"

#include "../engine/sample_cache.h"

#include <string.h>

/* Longest prefix first. Equal lengths keep the order from catalog.rs,
 * whose sort_by_key is stable. */
static const char *k_categories[] = {
    "splice_one_shots",
    "acoustic_note", "bowed_strings", "sound_effects",
    "sweep_swell",
    "piano_keys", "synth_lead", "synth_misc", "synth_note",
    "blip_blop",
    "ambience", "stab_hit", "bb_drums",
    "crackle", "scratch",
    "glitch", "guitar", "impact", "mallet",
    "brass", "chord", "click", "noise", "organ", "vocal",
    "bass", "buzz", "keys", "lick",
    "sfx"
};

static const char *k_stop[] = {
    "c", "d", "e", "f", "g", "a", "b", "am", "bm", "cm", "dm", "em", "fm", "gm",
    "ab", "bb", "db", "eb", "gb", "fsharp", "major", "minor", "m", "sus", "prsm",
    "msv", "mnrk", "ds", "ps", "os", "vc3", "note", "synth", "bass", "chord",
    "lead", "lick", "keys", "pad", "guitar", "piano", "rhodes", "organ", "arp",
    "brass", "pluck", "string", "strings", "drums", "vocal", "vox", "stab", "hit",
    "epiano", "acoustic", "ambient", "misc", "sfx", "melody", "one", "shots",
    "one_shots", "the", "of", "in", "with"
};

static void lower_copy(char *dst, int cap, const char *src) {
    int i = 0;
    if (!src) src = "";
    for (; src[i] && i + 1 < cap; i++) {
        char c = src[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        dst[i] = c;
    }
    dst[i] = 0;
}

static int starts(const char *s, const char *prefix) {
    while (*prefix) {
        if (*s++ != *prefix++) return 0;
    }
    return 1;
}

static int is_digits(const char *s) {
    if (!*s) return 0;
    for (; *s; s++) if (*s < '0' || *s > '9') return 0;
    return 1;
}

static int is_stop(const char *token) {
    unsigned i;
    for (i = 0; i < sizeof k_stop / sizeof k_stop[0]; i++) {
        if (strcmp(k_stop[i], token) == 0) return 1;
    }
    return 0;
}

static int is_bpm(const char *token) {
    size_t n = strlen(token);
    size_t i;
    if (n < 4 || strcmp(token + n - 3, "bpm") != 0) return 0;
    for (i = 0; i < n - 3; i++) {
        if (token[i] < '0' || token[i] > '9') return 0;
    }
    return 1;
}

static void copy_token(char *out, int cap, const char *src) {
    int i = 0;
    for (; src[i] && i + 1 < cap; i++) out[i] = src[i];
    out[i] = 0;
}

const char *rmplr_role_name(int role) {
    switch (role) {
    case RMPLR_ROLE_SYNTH: return "synth";
    case RMPLR_ROLE_BASS: return "bass";
    case RMPLR_ROLE_CHORD: return "chord";
    case RMPLR_ROLE_LEAD: return "lead";
    default: return "";
    }
}

int rmplr_role_of(const char *patch_id) {
    char name[96];
    lower_copy(name, (int)sizeof name, patch_id);
    if (starts(name, "chord_") || starts(name, "synth_misc_chord_") ||
        starts(name, "piano_keys_chord"))
        return RMPLR_ROLE_CHORD;
    if (starts(name, "bass_") || starts(name, "synth_note_bass_"))
        return RMPLR_ROLE_BASS;
    if (starts(name, "synth_lead_") || starts(name, "synth_note_lead_") ||
        starts(name, "acoustic_note_guitar_") || starts(name, "acoustic_note_flute_"))
        return RMPLR_ROLE_LEAD;
    if (starts(name, "synth_note_synth_") || starts(name, "synth_note_pad_") ||
        starts(name, "synth_note_organ_") || starts(name, "keys_keys_") ||
        starts(name, "keys_piano_") || starts(name, "organ_"))
        return RMPLR_ROLE_SYNTH;
    return RMPLR_ROLE_NONE;
}

int rmplr_category_of(const char *patch_id, char *out, int out_cap) {
    char name[96];
    unsigned i;
    if (!out || out_cap < 2) return -1;
    out[0] = 0;
    lower_copy(name, (int)sizeof name, patch_id);
    for (i = 0; i < sizeof k_categories / sizeof k_categories[0]; i++) {
        size_t n = strlen(k_categories[i]);
        if (starts(name, k_categories[i]) && name[n] == '_') {
            if ((int)n >= out_cap) n = (size_t)out_cap - 1;
            memcpy(out, k_categories[i], n);
            out[n] = 0;
            return 0;
        }
    }
    return 0;
}

int rmplr_family_of(const char *patch_id, char *out, int out_cap) {
    char rest[96];
    unsigned i;
    char *cursor;
    char *last = NULL;
    if (!out || out_cap < 2) return -1;
    out[0] = 0;
    lower_copy(rest, (int)sizeof rest, patch_id);
    for (i = 0; i < sizeof k_categories / sizeof k_categories[0]; i++) {
        size_t n = strlen(k_categories[i]);
        if (starts(rest, k_categories[i]) && rest[n] == '_') {
            memmove(rest, rest + n + 1, strlen(rest + n + 1) + 1);
            break;
        }
    }
    {
        char *us = strrchr(rest, '_');
        if (us && is_digits(us + 1)) *us = 0;
    }
    cursor = rest;
    while (*cursor) {
        char *start = cursor;
        while (*cursor && *cursor != '_') cursor++;
        if (*cursor == '_') {
            *cursor = 0;
            cursor++;
        }
        if (*start && !is_digits(start) && !is_stop(start) && !is_bpm(start))
            last = start;
        if (*cursor == 0) break;
    }
    if (!last) return 0;
    copy_token(out, out_cap, last);
    return 0;
}
