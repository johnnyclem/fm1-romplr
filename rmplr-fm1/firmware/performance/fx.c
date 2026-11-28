#include "fx.h"

#include <string.h>

void rmplr_fx_init(RmplrFx *fx) {
    int part;
    memset(fx, 0, sizeof *fx);
    for (part = 0; part < 4; part++) {
        fx->note[part].probability = 100;
        fx->note[part].ratchet = 1;
        fx->note[part].seed = 1u + (uint32_t)part * 17u;
    }
}

int rmplr_fx_apply(RmplrFx *fx, int part, int on, uint8_t *note, uint8_t *vel, int *shift) {
    RmplrNoteFx *nfx;
    uint32_t roll;
    int shifted;
    int wobble;
    if (shift) *shift = 0;
    if (!fx || !note || !vel || part < 0 || part > 3 || *note > 127) return 1;
    nfx = &fx->note[part];
    if (!on || *vel == 0) {
        uint8_t original = *note;
        if (!fx->shaped_ok[part][original]) return 0;
        *note = fx->shaped[part][original];
        fx->shaped_ok[part][original] = 0;
        return 1;
    }
    if (nfx->probability == 0) return 0;
    roll = nfx->seed * 1664525u + 1013904223u;
    nfx->seed = roll;
    if (nfx->probability < 100 && (roll % 100u) >= nfx->probability) {
        fx->shaped_ok[part][*note] = 0;
        return 0;
    }
    shifted = (int)*note + nfx->transpose;
    if (shifted < 0) shifted = 0;
    if (shifted > 127) shifted = 127;
    fx->shaped[part][*note] = (uint8_t)shifted;
    fx->shaped_ok[part][*note] = 1;
    *note = (uint8_t)shifted;
    if (nfx->humanize) {
        uint8_t span = nfx->humanize > 24 ? 24 : nfx->humanize;
        wobble = (int)((roll >> 8) % (span + 1u));
        shifted = (int)*vel + wobble - (int)(span / 2);
        if (shifted < 1) shifted = 1;
        if (shifted > 127) shifted = 127;
        *vel = (uint8_t)shifted;
        if (shift) *shift = wobble - (int)(span / 2);
    }
    return 1;
}

const char *rmplr_fx_name(int mode) {
    switch (mode) {
    case RMPLR_FX_ECHO: return "ECHO";
    case RMPLR_FX_DELAY: return "DELAY";
    case RMPLR_FX_ROOM: return "ROOM";
    default: return "OFF";
    }
}

static int push_ev(RmplrFx *fx, uint32_t when, int on, int part, uint8_t note, uint8_t vel) {
    int i;
    for (i = 0; i < RMPLR_FX_Q; i++) {
        if (fx->ev[i].used) continue;
        fx->ev[i].used = 1;
        fx->ev[i].when = when;
        fx->ev[i].on = on ? 1 : 0;
        fx->ev[i].note = note;
        fx->ev[i].vel = vel;
        fx->ev[i].part = (uint8_t)part;
        return 0;
    }
    return -1;
}

void rmplr_fx_ratchet(RmplrFx *fx, uint32_t now, unsigned step, int part, uint8_t note, uint8_t vel) {
    uint8_t repeats;
    unsigned slice;
    uint8_t i;
    if (!fx || note > 127 || vel == 0) return;
    if (part < 0 || part > 3) part = 0;
    repeats = fx->note[part].ratchet;
    if (repeats != 2 && repeats != 4) return;
    if (step < repeats) step = repeats;
    slice = step / repeats;
    if (slice == 0) slice = 1;
    for (i = 1; i < repeats; i++) {
        push_ev(fx, now + slice * i, 1, part, note, vel);
        push_ev(fx, now + slice * i + slice / 2u, 0, part, note, 0);
    }
}

void rmplr_fx_echo(RmplrFx *fx, uint32_t now, unsigned step, int part, uint8_t note, uint8_t vel) {
    uint8_t echo_vel;
    if (!fx || fx->mode != RMPLR_FX_ECHO || vel == 0 || note > 127) return;
    if (part < 0 || part > 3) part = 0;
    if (step == 0) step = 1;
    echo_vel = (uint8_t)(vel > 40 ? (vel * 2) / 3 : vel);
    push_ev(fx, now + step, 1, part, note, echo_vel);
    push_ev(fx, now + step + step, 0, part, note, 0);
}

int rmplr_fx_poll(RmplrFx *fx, uint32_t now, RmplrTrig *out, int cap) {
    int n = 0;
    int i;
    if (!fx || !out || cap <= 0) return 0;
    for (i = 0; i < RMPLR_FX_Q && n < cap; i++) {
        RmplrFxEv *ev = &fx->ev[i];
        if (!ev->used) continue;
        if ((int32_t)(now - ev->when) < 0) continue;
        out[n].on = ev->on;
        out[n].note = ev->note;
        out[n].vel = ev->vel;
        out[n].part = ev->part;
        n++;
        ev->used = 0;
    }
    return n;
}
