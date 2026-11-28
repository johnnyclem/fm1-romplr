#ifndef RMPLR_SAMPLER_H
#define RMPLR_SAMPLER_H

#include "sample_cache.h"
#include "voices.h"

#include <stdint.h>

#define RMPLR_CMD_QUEUE 64
#define RMPLR_FX_BUF 2048

enum {
    RMPLR_FX_OFF = 0,
    RMPLR_FX_ECHO = 1,  /* MIDI note echo, scheduled on the control thread */
    RMPLR_FX_DELAY = 2, /* one slap in this buffer */
    RMPLR_FX_ROOM = 3   /* slap plus two shorter taps */
};

typedef struct RmplrSampler {
    RmplrVoice voices[RMPLR_VOICES];
    const RmplrBank *bank;
    int patch_index;
    int part_patch[RMPLR_PARTS]; /* bank index per instrument, or -1 */
    int8_t part_tune[RMPLR_PARTS];
    int16_t part_level[RMPLR_PARTS];
    int16_t part_pan[RMPLR_PARTS];
    uint8_t part_mute[RMPLR_PARTS];
    uint8_t part_solo[RMPLR_PARTS];
    uint8_t send_delay[RMPLR_PARTS]; /* 0..127, into the one delay bus */
    uint8_t send_room[RMPLR_PARTS];
    uint8_t env_override[RMPLR_PARTS];
    uint16_t env_attack[RMPLR_PARTS];
    uint16_t env_decay[RMPLR_PARTS];
    uint16_t env_sustain[RMPLR_PARTS];
    uint16_t env_release[RMPLR_PARTS];
    int selected;
    uint32_t bank_rate;
    uint32_t age;
    int in_audio;
    uint32_t dropped_notes;
    uint8_t fx_mode;
    uint16_t fx_pos;
    int16_t fx_buf[RMPLR_FX_BUF];
    /* SPSC: control thread writes, audio callback reads. */
    volatile uint32_t q_w;
    volatile uint32_t q_r;
    uint8_t q_on[RMPLR_CMD_QUEUE];
    uint8_t q_note[RMPLR_CMD_QUEUE];
    uint8_t q_vel[RMPLR_CMD_QUEUE];
    uint8_t q_part[RMPLR_CMD_QUEUE];
} RmplrSampler;

void rmplr_sampler_init(RmplrSampler *sampler);
int rmplr_sampler_commit(RmplrSampler *sampler, const RmplrBank *bank, int index);
int rmplr_sampler_set_part(RmplrSampler *sampler, int part, int index);
int rmplr_sampler_set_fx(RmplrSampler *sampler, int mode);
int rmplr_sampler_note(RmplrSampler *sampler, int on, uint8_t note, uint8_t vel, int part);
void rmplr_sampler_render(RmplrSampler *sampler, int16_t *out, unsigned frames, uint32_t out_rate);
/* Interleaved L/R. Pan and the shared delay/room bus apply here. */
void rmplr_sampler_render_stereo(RmplrSampler *sampler, int16_t *lr, unsigned frames, uint32_t out_rate);

#endif
