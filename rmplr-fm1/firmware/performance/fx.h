#ifndef RMPLR_FX_H
#define RMPLR_FX_H

#include "../engine/sampler.h"
#include "sequencer.h"

/* MIDI echo lives here. Delay and room run inside the sampler render. */

#define RMPLR_FX_Q 8

typedef struct RmplrFxEv {
    uint32_t when;
    uint8_t on;
    uint8_t note;
    uint8_t vel;
    uint8_t part;
    uint8_t used;
} RmplrFxEv;

typedef struct RmplrNoteFx {
    int8_t transpose;      /* semitones */
    uint8_t probability;   /* 0..100. Default 100. Zero drops every note. */
    uint8_t ratchet;       /* 1 is a single note. 2 or 4 repeats inside the step. */
    uint8_t humanize;      /* 0..24. Velocity and record-time offset, not live delay. */
    uint32_t seed;
} RmplrNoteFx;

typedef struct RmplrFx {
    int mode;
    RmplrNoteFx note[4];
    uint8_t shaped[4][128];
    uint8_t shaped_ok[4][128];
    RmplrFxEv ev[RMPLR_FX_Q];
} RmplrFx;

void rmplr_fx_init(RmplrFx *fx);
const char *rmplr_fx_name(int mode);

/* Transpose, probability, and humanize. Note-off uses the note the on became.
 * Returns 0 when the note is dropped. `shift` is a bounded record-time offset. */
int rmplr_fx_apply(RmplrFx *fx, int part, int on, uint8_t *note, uint8_t *vel, int *shift);

void rmplr_fx_echo(RmplrFx *fx, uint32_t now, unsigned step, int part, uint8_t note, uint8_t vel);
void rmplr_fx_ratchet(RmplrFx *fx, uint32_t now, unsigned step, int part, uint8_t note, uint8_t vel);
int rmplr_fx_poll(RmplrFx *fx, uint32_t now, RmplrTrig *out, int cap);

#endif
