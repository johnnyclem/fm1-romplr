#include "arp.h"

#include "../engine/mul.h"

#include <string.h>

void rmplr_arp_init(RmplrArp *arp) {
    int part;
    memset(arp, 0, sizeof *arp);
    arp->rng = 1u;
    for (part = 0; part < 4; part++) {
        arp->pattern[part] = RMPLR_ARP_UP;
        arp->rate[part] = 2;
        arp->octaves[part] = 1;
        arp->gate[part] = 80;
        arp->dir[part] = 1;
    }
}

const char *rmplr_arp_pattern_name(int pattern) {
    switch (pattern) {
    case RMPLR_ARP_DOWN: return "DOWN";
    case RMPLR_ARP_UPDOWN: return "UP/DOWN";
    case RMPLR_ARP_RANDOM: return "RANDOM";
    case RMPLR_ARP_PLAYED: return "PLAYED";
    default: return "UP";
    }
}

static int clamp_part(int part) {
    if (part < 0 || part > 3) return 0;
    return part;
}

static int bit_on(const RmplrArp *arp, int part, int note) {
    return (arp->down[part][(unsigned)note >> 3] >> (note & 7)) & 1;
}

static void set_bit(RmplrArp *arp, int part, int note, int down) {
    uint8_t mask = (uint8_t)(1u << (note & 7));
    uint8_t *cell = &arp->down[part][(unsigned)note >> 3];
    if (down) *cell = (uint8_t)(*cell | mask);
    else *cell = (uint8_t)(*cell & (uint8_t)~mask);
}

void rmplr_arp_key_part(RmplrArp *arp, int part, int note, int down) {
    int i;
    if (!arp || note < 0 || note > 127) return;
    part = clamp_part(part);
    arp->focus = part;
    if (!down && arp->latch[part]) return;
    set_bit(arp, part, note, down);
    if (down) {
        if (arp->played_n[part] < 16) {
            arp->played[part][arp->played_n[part]] = (uint8_t)note;
            arp->played_vel[part][arp->played_n[part]] = 100;
            arp->played_n[part]++;
        }
        return;
    }
    for (i = 0; i < arp->played_n[part]; i++) {
        if (arp->played[part][i] != (uint8_t)note) continue;
        memmove(&arp->played[part][i], &arp->played[part][i + 1],
                (size_t)(arp->played_n[part] - i - 1));
        memmove(&arp->played_vel[part][i], &arp->played_vel[part][i + 1],
                (size_t)(arp->played_n[part] - i - 1));
        arp->played_n[part]--;
        break;
    }
}

void rmplr_arp_key(RmplrArp *arp, int note, int down) {
    if (!arp) return;
    rmplr_arp_key_part(arp, arp->focus, note, down);
}

int rmplr_arp_held(const RmplrArp *arp) {
    int n = 0;
    int i;
    int part;
    if (!arp) return 0;
    part = clamp_part(arp->focus);
    for (i = 0; i < 128; i++) if (bit_on(arp, part, i)) n++;
    return n;
}

unsigned rmplr_arp_step_samples(const RmplrArp *arp, int part, uint32_t rate, int bpm) {
    unsigned quarter;
    unsigned div;
    unsigned swing;
    if (rate == 0) rate = 22050;
    if (bpm <= 0) bpm = 120;
    part = clamp_part(part);
    quarter = rmplr_mul_div_u(rate, 60u, (uint32_t)bpm);
    div = 1u << (arp && arp->rate[part] < 4 ? arp->rate[part] : 2);
    if (quarter < div) return 1;
    swing = arp ? arp->swing[part] : 0;
    if (swing > 50) swing = 50;
    if (swing && arp->cursor[part] & 1)
        return quarter / div + (quarter / div) * swing / 100u;
    return quarter / div;
}

static int collect(const RmplrArp *arp, int part, uint8_t *notes, int cap) {
    int n = 0;
    int octs = arp->octaves[part];
    int octave, i;
    if (octs < 1) octs = 1;
    if (octs > 3) octs = 3;
    if (arp->pattern[part] == RMPLR_ARP_PLAYED) {
        for (octave = 0; octave < octs; octave++) {
            for (i = 0; i < arp->played_n[part] && n < cap; i++) {
                int note = (int)arp->played[part][i] + 12 * octave;
                if (note <= 127) notes[n++] = (uint8_t)note;
            }
        }
        return n;
    }
    for (octave = 0; octave < octs; octave++) {
        for (i = 0; i < 128 && n < cap; i++) {
            int note;
            if (!bit_on(arp, part, i)) continue;
            note = i + 12 * octave;
            if (note <= 127) notes[n++] = (uint8_t)note;
        }
    }
    return n;
}

static int pick_index(RmplrArp *arp, int part, int count) {
    int pattern = arp->pattern[part];
    int index;
    if (count <= 0) return -1;
    if (pattern == RMPLR_ARP_RANDOM) {
        arp->rng = arp->rng * 1664525u + 1013904223u;
        return (int)(arp->rng % (uint32_t)count);
    }
    if (pattern == RMPLR_ARP_DOWN) {
        index = arp->cursor[part];
        if (index < 0 || index >= count) index = count - 1;
        arp->cursor[part] = index - 1;
        if (arp->cursor[part] < 0) arp->cursor[part] = count - 1;
        return index;
    }
    if (pattern == RMPLR_ARP_UPDOWN) {
        index = arp->cursor[part];
        if (index < 0 || index >= count) index = 0;
        if (arp->dir[part] >= 0) {
            arp->cursor[part] = index + 1;
            if (arp->cursor[part] >= count) {
                arp->dir[part] = -1;
                arp->cursor[part] = count - 2;
                if (arp->cursor[part] < 0) arp->cursor[part] = 0;
            }
        } else {
            arp->cursor[part] = index - 1;
            if (arp->cursor[part] < 0) {
                arp->dir[part] = 1;
                arp->cursor[part] = count > 1 ? 1 : 0;
            }
        }
        return index;
    }
    index = arp->cursor[part];
    if (index < 0 || index >= count) index = 0;
    arp->cursor[part] = (index + 1) % count;
    return index;
}

int rmplr_arp_fire(RmplrArp *arp, int part, RmplrTrig *out, int cap) {
    uint8_t notes[32];
    int count;
    int index;
    int n = 0;
    if (!arp || !out || cap <= 0) return 0;
    part = clamp_part(part);
    if (!arp->enabled[part] && !arp->on) return 0;
    count = collect(arp, part, notes, 32);
    if (count <= 0) {
        if (arp->busy[part] && n < cap) {
            out[n].on = 0;
            out[n].note = arp->sounding[part];
            out[n].vel = 0;
            out[n].part = (uint8_t)part;
            n++;
            arp->busy[part] = 0;
        }
        return n;
    }
    if (arp->busy[part] && n < cap) {
        out[n].on = 0;
        out[n].note = arp->sounding[part];
        out[n].vel = 0;
        out[n].part = (uint8_t)part;
        n++;
        arp->busy[part] = 0;
    }
    index = pick_index(arp, part, count);
    if (index >= 0 && n < cap) {
        out[n].on = 1;
        out[n].note = notes[index];
        out[n].vel = 100;
        out[n].part = (uint8_t)part;
        n++;
        arp->sounding[part] = notes[index];
        arp->busy[part] = 1;
    }
    return n;
}

int rmplr_arp_poll(RmplrArp *arp, uint32_t clock, uint32_t rate, int bpm,
                   RmplrTrig *out, int cap) {
    int part;
    int n = 0;
    int guard = 0;
    if (!arp || !out || cap <= 0) return 0;
    for (part = 0; part < 4; part++) {
        unsigned step;
        if (!arp->enabled[part]) continue;
        step = rmplr_arp_step_samples(arp, part, rate, bpm);
        if (step == 0) step = 1;
        if (arp->busy[part] && arp->gate[part] < 100 &&
            (int32_t)(clock - arp->off_clock[part]) >= 0 && n < cap) {
            out[n].on = 0;
            out[n].note = arp->sounding[part];
            out[n].vel = 0;
            out[n].part = (uint8_t)part;
            n++;
            arp->busy[part] = 0;
        }
        while ((int32_t)(clock - arp->next_clock[part]) >= 0 && n < cap && guard++ < 8) {
            int got = rmplr_arp_fire(arp, part, out + n, cap - n);
            unsigned gate;
            n += got;
            arp->next_clock[part] += step;
            gate = arp->gate[part] > 100 ? 100 : arp->gate[part];
            arp->off_clock[part] = arp->next_clock[part] - step + (step * gate) / 100u;
            if (arp->off_clock[part] == arp->next_clock[part] - step)
                arp->off_clock[part]++;
        }
    }
    return n;
}

int rmplr_arp_stop(RmplrArp *arp, int part, RmplrTrig *out, int cap) {
    int n = 0;
    int i;
    int any = 0;
    if (!arp) return 0;
    part = clamp_part(part);
    arp->enabled[part] = 0;
    if (arp->busy[part] && out && cap > 0) {
        out[0].on = 0;
        out[0].note = arp->sounding[part];
        out[0].vel = 0;
        out[0].part = (uint8_t)part;
        n = 1;
    }
    arp->busy[part] = 0;
    for (i = 0; i < 4; i++) if (arp->enabled[i]) any = 1;
    arp->on = any;
    return n;
}
