#include "voices.h"

#include "envelope.h"
#include "mul.h"
#include "sample_cache.h"

void rmplr_voice_clear(RmplrVoice *voice) {
    voice->active = 0;
    voice->pcm = 0;
    voice->frames = 0;
    voice->looping = 0;
    voice->play = RMPLR_PLAY_ONESHOT;
    voice->release_at = UINT32_MAX;
    voice->elapsed = 0;
    voice->pos_q16 = 0;
    voice->part_level_q15 = RMPLR_Q15_ONE;
}

/* Later passes restart at loop_start + xfade. The fade already played that head. */
static uint32_t loop_restart(const RmplrVoice *voice) {
    uint32_t restart = voice->loop_start + voice->xfade;
    if (voice->loop_end <= voice->loop_start) return voice->loop_start;
    if (restart >= voice->loop_end) return voice->loop_start;
    return restart;
}

static int32_t sample_at(const RmplrVoice *voice, uint32_t index) {
    if (voice->looping && voice->loop_end > voice->loop_start) {
        uint32_t restart = loop_restart(voice);
        uint32_t span = voice->loop_end - restart;
        if (index >= voice->loop_end && span > 0)
            index = restart + ((index - voice->loop_end) % span);
    }
    if (index >= voice->frames) return 0;
    return voice->pcm[index];
}

static int32_t lerp_raw(const int16_t *pcm, uint32_t frames, uint32_t index, uint32_t frac) {
    int32_t a, b;
    if (index >= frames) return 0;
    a = pcm[index];
    b = (index + 1u < frames) ? pcm[index + 1u] : a;
    return a + rmplr_mul_q16(b - a, (int32_t)frac);
}

static void wrap_loop(RmplrVoice *voice) {
    uint32_t end_q;
    uint32_t start_q;
    uint32_t span;
    uint32_t restart;
    if (!voice->looping || voice->loop_end <= voice->loop_start) return;
    end_q = voice->loop_end << 16;
    if (voice->pos_q16 < end_q) return;
    restart = loop_restart(voice);
    start_q = restart << 16;
    span = end_q - start_q;
    if (span == 0) voice->pos_q16 = voice->loop_start << 16;
    else voice->pos_q16 = start_q + ((voice->pos_q16 - end_q) % span);
}

void rmplr_voice_render(RmplrVoice *voice, int32_t *mix, unsigned count) {
    unsigned i;
    if (!voice->active || !voice->pcm || voice->frames < 2 || voice->speed_q16 == 0) return;
    for (i = 0; i < count; i++) {
        uint32_t frame = voice->elapsed;
        uint32_t index;
        uint32_t frac;
        int32_t raw, amp, y;
        int dead = 0;
        int oneshot = voice->play == RMPLR_PLAY_ONESHOT;
        int in_fade;
        amp = rmplr_envelope(frame, voice->attack, voice->decay, voice->sustain,
                             voice->release_at, voice->release_samp, oneshot, &dead);
        if (dead) {
            voice->active = 0;
            return;
        }
        index = voice->pos_q16 >> 16;
        frac = voice->pos_q16 & 0xffffu;
        if (voice->play != RMPLR_PLAY_LOOP && index >= voice->frames) {
            voice->active = 0;
            return;
        }
        in_fade = voice->looping && voice->xfade > 0 && voice->loop_end > voice->xfade &&
                  index + voice->xfade >= voice->loop_end && index < voice->loop_end;
        if (in_fade) {
            uint32_t fade_from = voice->loop_end - voice->xfade;
            uint32_t into = index - fade_from;
            uint32_t fade_q = (into << 16) | frac;
            uint32_t t = rmplr_mul_div_u(fade_q, (uint32_t)RMPLR_Q15_ONE, voice->xfade << 16);
            int32_t end_s = lerp_raw(voice->pcm, voice->frames, index, frac);
            int32_t start_s = lerp_raw(voice->pcm, voice->frames, voice->loop_start + into, frac);
            if (t > (uint32_t)RMPLR_Q15_ONE) t = (uint32_t)RMPLR_Q15_ONE;
            raw = end_s + rmplr_mul_q15(start_s - end_s, (int32_t)t);
        } else if (!voice->looping && index + 1u >= voice->frames) {
            raw = index < voice->frames ? voice->pcm[index] : 0;
        } else {
            int32_t a = sample_at(voice, index);
            int32_t b = sample_at(voice, index + 1u);
            raw = a + rmplr_mul_q16(b - a, (int32_t)frac);
        }
        y = rmplr_mul_q15(raw, amp);
        y = rmplr_mul_q15(y, voice->gain_q15);
        y = rmplr_mul_q15(y, voice->level_q15);
        y = rmplr_mul_q15(y, voice->part_level_q15 ? voice->part_level_q15 : (int16_t)RMPLR_Q15_ONE);
        y = rmplr_mul_q15(y, voice->vel_q15);
        mix[i] += y;
        voice->elapsed = frame + 1;
        if (!voice->looping && index + 1u >= voice->frames) {
            voice->active = 0;
            return;
        }
        voice->pos_q16 += voice->speed_q16;
        if (voice->looping) wrap_loop(voice);
    }
}
