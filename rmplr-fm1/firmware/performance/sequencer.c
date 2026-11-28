#include "sequencer.h"

#include "../engine/mul.h"

#include <string.h>

void rmplr_seq_init(RmplrSeq *seq) {
    memset(seq, 0, sizeof *seq);
    seq->bars = 1;
    seq->bpm = 120;
    seq->loop_bars = 4;
    seq->active_step = -1;
}

unsigned rmplr_seq_step_samples(const RmplrSeq *seq, uint32_t rate) {
    unsigned bpm = seq && seq->bpm > 0 ? (unsigned)seq->bpm : 120u;
    if (rate == 0) rate = 22050;
    /* 16th notes: rate * 60 / bpm / 4 */
    return rate * 60u / bpm / 4u;
}

int rmplr_seq_due(RmplrSeq *seq, int running, uint32_t clock, uint32_t rate) {
    unsigned step_len;
    if (!seq || !running) return 0;
    step_len = rmplr_seq_step_samples(seq, rate);
    if (step_len == 0) step_len = 1;
    if (seq->next_clock == 0 && seq->active_step < 0) seq->next_clock = clock;
    if (clock < seq->next_clock) return 0;
    seq->active_step = (seq->active_step + 1) % RMPLR_SEQ_STEPS;
    seq->next_clock += step_len;
    return 1;
}

int rmplr_seq_fire(RmplrSeq *seq, RmplrTrig *out, int cap) {
    int n = 0;
    int track;
    int step;
    if (!seq || !out || cap <= 0) return 0;
    step = seq->active_step;
    if (step < 0 || step >= RMPLR_SEQ_STEPS) return 0;
    for (track = 0; track < RMPLR_SEQ_TRACKS; track++) {
        if ((seq->held_mask & (uint8_t)(1u << track)) == 0) continue;
        if (n < cap) {
            out[n].on = 0;
            out[n].note = seq->held_note[track];
            out[n].vel = 0;
            out[n].part = (uint8_t)track;
            n++;
        }
        seq->held_mask = (uint8_t)(seq->held_mask & ~(uint8_t)(1u << track));
    }
    for (track = 0; track < RMPLR_SEQ_TRACKS; track++) {
        RmplrStep *slot = &seq->step[track][step];
        /* A recorded MIDI loop owns the track. The step grid stays editable. */
        if (seq->loop_track[track].count) continue;
        if (!slot->on || slot->vel == 0) continue;
        if (n < cap) {
            out[n].on = 1;
            out[n].note = slot->note;
            out[n].vel = slot->vel;
            out[n].part = (uint8_t)track;
            n++;
            seq->held_note[track] = slot->note;
            seq->held_mask = (uint8_t)(seq->held_mask | (uint8_t)(1u << track));
        }
    }
    return n;
}

int rmplr_seq_release(RmplrSeq *seq, RmplrTrig *out, int cap) {
    int n = 0;
    int track;
    if (!seq || !out || cap <= 0) return 0;
    for (track = 0; track < RMPLR_SEQ_TRACKS; track++) {
        if ((seq->held_mask & (uint8_t)(1u << track)) == 0) continue;
        if (n < cap) {
            out[n].on = 0;
            out[n].note = seq->held_note[track];
            out[n].vel = 0;
            out[n].part = (uint8_t)track;
            n++;
        }
    }
    seq->held_mask = 0;
    return n;
}

void rmplr_seq_capture(RmplrSeq *seq, int part, uint8_t note, uint8_t vel) {
    int step;
    RmplrStep *slot;
    if (!seq || part < 0 || part >= RMPLR_SEQ_TRACKS || vel == 0 || note > 127) return;
    step = seq->active_step;
    if (step < 0 || step >= RMPLR_SEQ_STEPS) step = 0;
    slot = &seq->step[part][step];
    if (slot->on && slot->note == note) {
        slot->on = 0;
        return;
    }
    slot->on = 1;
    slot->note = note;
    slot->vel = vel;
}

static int bars_ok(int bars) {
    return bars == 1 || bars == 2 || bars == 4 || bars == 8 || bars == 16;
}

int rmplr_seq_set_bars(RmplrSeq *seq, int bars) {
    if (!seq || seq->loop_locked || !bars_ok(bars)) return -1;
    seq->loop_bars = bars;
    return 0;
}

uint32_t rmplr_seq_loop_samples(const RmplrSeq *seq, uint32_t rate) {
    unsigned bpm = seq && seq->bpm > 0 ? (unsigned)seq->bpm : 120u;
    unsigned bars = seq && bars_ok(seq->loop_bars) ? (unsigned)seq->loop_bars : 4u;
    if (rate == 0) rate = 22050;
    /* One bar is four beats: rate * 60 / bpm * 4 * bars = rate * 240 * bars / bpm. */
    return rmplr_mul_div_u(rate, 240u * bars, bpm);
}

static uint32_t loop_tick(const RmplrSeq *seq, uint32_t clock) {
    uint32_t age;
    uint32_t tick;
    if (!seq->loop_len) return 0;
    age = clock >= seq->loop_seen ? clock - seq->loop_seen : 0;
    tick = seq->playhead + age;
    return tick % seq->loop_len;
}

void rmplr_seq_loop_begin(RmplrSeq *seq, int part, uint32_t rate, uint32_t clock) {
    RmplrLoopTrack *track;
    if (!seq || part < 0 || part >= RMPLR_SEQ_TRACKS) return;
    track = &seq->loop_track[part];
    memcpy(track->undo, track->ev, sizeof track->undo);
    track->undo_count = track->count;
    track->confirm = 0;
    if (!seq->loop_locked) {
        if (!bars_ok(seq->loop_bars)) seq->loop_bars = 4;
        seq->loop_len = rmplr_seq_loop_samples(seq, rate);
        if (seq->loop_len < 16) seq->loop_len = 16;
        seq->loop_locked = 1;
        seq->loop_origin = clock;
        seq->loop_seen = clock;
        seq->playhead = 0;
    }
}

static int find_open(RmplrLoopTrack *track, uint8_t note) {
    int i;
    for (i = 0; i < track->open_n; i++) {
        uint8_t idx = track->open_i[i];
        if (idx < track->count && track->ev[idx].note == note) return i;
    }
    return -1;
}

static void close_open(RmplrLoopTrack *track, int slot, uint32_t tick, uint32_t len) {
    uint8_t idx = track->open_i[slot];
    RmplrLoopEv *ev = &track->ev[idx];
    uint32_t start = ev->tick;
    uint32_t dur = tick >= start ? tick - start : (len - start) + tick;
    if (dur == 0) dur = 1;
    if (dur > 65535u) dur = 65535u;
    ev->dur = (uint16_t)dur;
    track->open_i[slot] = track->open_i[track->open_n - 1];
    track->open_n--;
}

void rmplr_seq_loop_write(RmplrSeq *seq, int part, int on, uint8_t note, uint8_t vel,
                          uint32_t clock, uint8_t source) {
    RmplrLoopTrack *track;
    uint32_t tick;
    int slot;
    if (!seq || part < 0 || part >= RMPLR_SEQ_TRACKS || note > 127) return;
    track = &seq->loop_track[part];
    tick = loop_tick(seq, clock);
    if (!on || vel == 0) {
        slot = find_open(track, note);
        if (slot >= 0) close_open(track, slot, tick, seq->loop_len ? seq->loop_len : 1);
        return;
    }
    if (track->count >= RMPLR_LOOP_CAP || track->open_n >= 8) return;
    track->ev[track->count].tick = tick;
    track->ev[track->count].dur = 0;
    track->ev[track->count].note = note;
    track->ev[track->count].vel = vel;
    track->ev[track->count].source = source;
    track->ev[track->count].flags = RMPLR_LEV_FRESH;
    track->open_i[track->open_n++] = track->count;
    track->count++;
}

static int push_trig(RmplrTrig *out, int n, int cap, int on, int note, int vel, int part) {
    if (n >= cap) return n;
    out[n].on = on ? 1 : 0;
    out[n].note = (uint8_t)note;
    out[n].vel = (uint8_t)vel;
    out[n].part = (uint8_t)part;
    return n + 1;
}

static int crossed(uint32_t tick, uint32_t from, uint32_t to) {
    if (to < from) return 0;
    return tick > from && tick <= to;
}

static int emit_span(RmplrSeq *seq, uint32_t from, uint32_t to, int include_zero,
                     RmplrTrig *out, int n, int cap) {
    int part;
    int i;
    for (part = 0; part < RMPLR_SEQ_TRACKS; part++) {
        RmplrLoopTrack *track = &seq->loop_track[part];
        for (i = 0; i < track->count; i++) {
            RmplrLoopEv *ev = &track->ev[i];
            uint32_t off;
            int fresh = (ev->flags & RMPLR_LEV_FRESH) != 0;
            if (fresh) continue;
            if ((include_zero && ev->tick == 0 && from == 0) || crossed(ev->tick, from, to))
                n = push_trig(out, n, cap, 1, ev->note, ev->vel, part);
            if (ev->dur == 0) continue;
            off = ev->tick + ev->dur;
            if (off > seq->loop_len) off -= seq->loop_len;
            else if (off == seq->loop_len) off = 0;
            if (off == ev->tick) continue;
            if ((include_zero && off == 0 && from == 0) || crossed(off, from, to))
                n = push_trig(out, n, cap, 0, ev->note, 0, part);
        }
    }
    return n;
}

static void clear_fresh(RmplrSeq *seq) {
    int part, i;
    for (part = 0; part < RMPLR_SEQ_TRACKS; part++) {
        RmplrLoopTrack *track = &seq->loop_track[part];
        for (i = 0; i < track->count; i++)
            track->ev[i].flags = (uint8_t)(track->ev[i].flags & (uint8_t)~RMPLR_LEV_FRESH);
    }
}

int rmplr_seq_loop_poll(RmplrSeq *seq, uint32_t clock, RmplrTrig *out, int cap) {
    uint32_t elapsed;
    uint32_t from;
    uint32_t left;
    int n = 0;
    int guard = 0;
    if (!seq || !out || cap <= 0) return 0;
    if (!seq->playing || !seq->loop_locked || seq->loop_len == 0) {
        seq->loop_seen = clock;
        return 0;
    }
    if (seq->loop_kick) {
        seq->loop_kick = 0;
        /* A restarted transport plays the take from the downbeat. Notes
         * recorded after this poll stay fresh until the loop wraps. */
        clear_fresh(seq);
        n = emit_span(seq, 0, 0, 1, out, n, cap);
    }
    if (clock < seq->loop_seen) seq->loop_seen = clock;
    elapsed = clock - seq->loop_seen;
    seq->loop_seen = clock;
    from = seq->playhead;
    left = elapsed;
    while (left > 0 && guard++ < 8) {
        uint32_t room = seq->loop_len - from;
        if (left < room) {
            n = emit_span(seq, from, from + left, 0, out, n, cap);
            from += left;
            left = 0;
            break;
        }
        n = emit_span(seq, from, seq->loop_len, 0, out, n, cap);
        clear_fresh(seq);
        left -= room;
        from = 0;
        n = emit_span(seq, 0, 0, 1, out, n, cap);
        if (left == 0) break;
    }
    seq->playhead = from;
    return n;
}

int rmplr_seq_loop_release(RmplrSeq *seq, RmplrTrig *out, int cap) {
    int n = 0;
    int part, i;
    if (!seq || !out || cap <= 0) return 0;
    for (part = 0; part < RMPLR_SEQ_TRACKS; part++) {
        RmplrLoopTrack *track = &seq->loop_track[part];
        for (i = 0; i < track->open_n && n < cap; i++) {
            uint8_t idx = track->open_i[i];
            if (idx >= track->count) continue;
            n = push_trig(out, n, cap, 0, track->ev[idx].note, 0, part);
        }
        track->open_n = 0;
    }
    return n;
}

void rmplr_seq_loop_undo(RmplrSeq *seq, int part) {
    RmplrLoopTrack *track;
    if (!seq || part < 0 || part >= RMPLR_SEQ_TRACKS) return;
    track = &seq->loop_track[part];
    memcpy(track->ev, track->undo, sizeof track->ev);
    track->count = track->undo_count;
    track->open_n = 0;
    track->confirm = 0;
}

int rmplr_seq_loop_clear(RmplrSeq *seq, int part) {
    RmplrLoopTrack *track;
    if (!seq || part < 0 || part >= RMPLR_SEQ_TRACKS) return -1;
    track = &seq->loop_track[part];
    if (!track->confirm) {
        track->confirm = 1;
        return 0;
    }
    track->count = 0;
    track->open_n = 0;
    track->confirm = 0;
    return 1;
}

static int put_u16(uint8_t *dst, int cap, int at, unsigned v) {
    if (at < 0 || at + 2 > cap) return -1;
    dst[at] = (uint8_t)v;
    dst[at + 1] = (uint8_t)(v >> 8);
    return at + 2;
}

static int put_u32(uint8_t *dst, int cap, int at, uint32_t v) {
    if (at < 0 || at + 4 > cap) return -1;
    dst[at] = (uint8_t)v;
    dst[at + 1] = (uint8_t)(v >> 8);
    dst[at + 2] = (uint8_t)(v >> 16);
    dst[at + 3] = (uint8_t)(v >> 24);
    return at + 4;
}

static unsigned get_u16(const uint8_t *src) {
    return (unsigned)src[0] | ((unsigned)src[1] << 8);
}

static uint32_t get_u32(const uint8_t *src) {
    return (uint32_t)src[0] | ((uint32_t)src[1] << 8) |
           ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
}

int rmplr_seq_export(const RmplrSeq *seq, const int part_patch[4], uint8_t *dst, int cap) {
    int at = 0;
    int part, step, i;
    if (!seq || !dst || cap < 32) return -1;
    if (at + 4 > cap) return -1;
    dst[0] = 'R'; dst[1] = 'S'; dst[2] = 'E'; dst[3] = 'T';
    at = 4;
    at = put_u16(dst, cap, at, 1);
    at = put_u16(dst, cap, at, (unsigned)(seq->bpm > 0 ? seq->bpm : 120));
    at = put_u16(dst, cap, at, (unsigned)seq->loop_bars);
    at = put_u16(dst, cap, at, seq->loop_locked ? 1u : 0u);
    at = put_u32(dst, cap, at, seq->loop_len);
    if (at < 0) return -1;
    for (part = 0; part < 4; part++) {
        int patch = part_patch ? part_patch[part] : -1;
        at = put_u16(dst, cap, at, (unsigned)(int16_t)patch);
        if (at < 0) return -1;
    }
    for (part = 0; part < RMPLR_SEQ_TRACKS; part++) {
        const RmplrLoopTrack *track = &seq->loop_track[part];
        if (at >= cap) return -1;
        dst[at++] = track->count;
        for (i = 0; i < track->count; i++) {
            const RmplrLoopEv *ev = &track->ev[i];
            at = put_u32(dst, cap, at, ev->tick);
            at = put_u16(dst, cap, at, ev->dur);
            if (at < 0 || at + 4 > cap) return -1;
            dst[at++] = ev->note;
            dst[at++] = ev->vel;
            dst[at++] = ev->source;
            dst[at++] = 0; /* a loaded loop is not fresh */
        }
    }
    for (part = 0; part < RMPLR_SEQ_TRACKS; part++) {
        for (step = 0; step < RMPLR_SEQ_STEPS; step++) {
            if (at + 3 > cap) return -1;
            dst[at++] = seq->step[part][step].on;
            dst[at++] = seq->step[part][step].note;
            dst[at++] = seq->step[part][step].vel;
        }
    }
    return at;
}

int rmplr_seq_import(RmplrSeq *seq, int part_patch[4], const uint8_t *src, int len) {
    int at = 0;
    int part, step, i;
    unsigned version;
    if (!seq || !src || len < 20) return -1;
    if (src[0] != 'R' || src[1] != 'S' || src[2] != 'E' || src[3] != 'T') return -1;
    at = 4;
    version = get_u16(src + at); at += 2;
    if (version != 1) return -1;
    seq->bpm = (int)get_u16(src + at); at += 2;
    seq->loop_bars = (int)get_u16(src + at); at += 2;
    seq->loop_locked = get_u16(src + at) ? 1 : 0; at += 2;
    seq->loop_len = get_u32(src + at); at += 4;
    if (!bars_ok(seq->loop_bars)) seq->loop_bars = 4;
    for (part = 0; part < 4; part++) {
        int16_t patch;
        if (at + 2 > len) return -1;
        patch = (int16_t)get_u16(src + at); at += 2;
        if (part_patch) part_patch[part] = patch;
    }
    for (part = 0; part < RMPLR_SEQ_TRACKS; part++) {
        RmplrLoopTrack *track = &seq->loop_track[part];
        unsigned count;
        if (at >= len) return -1;
        count = src[at++];
        if (count > RMPLR_LOOP_CAP) return -1;
        track->count = (uint8_t)count;
        track->open_n = 0;
        track->confirm = 0;
        for (i = 0; i < (int)count; i++) {
            if (at + 10 > len) return -1;
            track->ev[i].tick = get_u32(src + at); at += 4;
            track->ev[i].dur = (uint16_t)get_u16(src + at); at += 2;
            track->ev[i].note = src[at++];
            track->ev[i].vel = src[at++];
            track->ev[i].source = src[at++];
            track->ev[i].flags = 0;
            at++;
        }
        track->undo_count = 0;
    }
    for (part = 0; part < RMPLR_SEQ_TRACKS; part++) {
        for (step = 0; step < RMPLR_SEQ_STEPS; step++) {
            if (at + 3 > len) return -1;
            seq->step[part][step].on = src[at++];
            seq->step[part][step].note = src[at++];
            seq->step[part][step].vel = src[at++];
        }
    }
    return 0;
}
