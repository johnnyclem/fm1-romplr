#ifndef RMPLR_VOICES_H
#define RMPLR_VOICES_H

#include <stdint.h>

#define RMPLR_VOICES 8
#define RMPLR_ZONES 4

typedef struct RmplrVoice {
    uint8_t active;
    uint8_t note;
    uint8_t oneshot;
    uint8_t root;
    uint8_t part;
    uint8_t play;        /* RMPLR_PLAY_* */
    uint8_t looping;     /* sustain wrap is active */
    uint8_t pitch_note;  /* note plus part tune */
    const int16_t *pcm;
    uint32_t frames;
    uint32_t pos_q16;
    uint32_t speed_q16;
    uint32_t elapsed;
    uint32_t release_at;
    uint32_t age;
    uint32_t attack;
    uint32_t decay;
    uint32_t release_samp;
    uint32_t loop_start;
    uint32_t loop_end;
    uint32_t xfade;
    int16_t sustain;
    int16_t gain_q15;
    int16_t level_q15;
    int16_t part_level_q15;
    int16_t vel_q15;
    int16_t pan_q15;
} RmplrVoice;

void rmplr_voice_clear(RmplrVoice *voice);
void rmplr_voice_render(RmplrVoice *voice, int32_t *mix, unsigned count);

#endif
