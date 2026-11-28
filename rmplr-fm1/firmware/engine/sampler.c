#include "sampler.h"

#include "envelope.h"
#include "mul.h"

#include <string.h>

static void barrier(void) {
    /* Compiler barrier. The note queue is one core: the main loop publishes,
     * the audio interrupt consumes. pi32v2 clang has no __sync_synchronize. */
    __asm__ volatile("" ::: "memory");
}

void rmplr_sampler_init(RmplrSampler *sampler) {
    int i;
    memset(sampler, 0, sizeof *sampler);
    sampler->patch_index = -1;
    for (i = 0; i < RMPLR_PARTS; i++) {
        sampler->part_patch[i] = -1;
        sampler->part_level[i] = RMPLR_Q15_ONE;
        sampler->env_sustain[i] = RMPLR_Q15_ONE;
    }
    for (i = 0; i < RMPLR_VOICES; i++) rmplr_voice_clear(&sampler->voices[i]);
}

int rmplr_sampler_commit(RmplrSampler *sampler, const RmplrBank *bank, int index) {
    if (!sampler || sampler->in_audio) return -1;
    if (!bank || index < 0 || index >= bank->count) return -1;
    sampler->bank = bank;
    sampler->patch_index = index;
    sampler->bank_rate = bank->sample_rate ? bank->sample_rate : 22050;
    return 0;
}

int rmplr_sampler_set_part(RmplrSampler *sampler, int part, int index) {
    if (!sampler || sampler->in_audio) return -1;
    if (part < 0 || part >= RMPLR_PARTS) return -1;
    sampler->part_patch[part] = index;
    return 0;
}

int rmplr_sampler_set_fx(RmplrSampler *sampler, int mode) {
    if (!sampler || sampler->in_audio) return -1;
    if (mode < RMPLR_FX_OFF || mode > RMPLR_FX_ROOM) return -1;
    if (mode != sampler->fx_mode) memset(sampler->fx_buf, 0, sizeof sampler->fx_buf);
    sampler->fx_mode = (uint8_t)mode;
    sampler->fx_pos = 0;
    if (mode == RMPLR_FX_DELAY || mode == RMPLR_FX_ROOM) {
        int i;
        for (i = 0; i < RMPLR_PARTS; i++) {
            if (!sampler->send_delay[i]) sampler->send_delay[i] = 80;
            if (mode == RMPLR_FX_ROOM && !sampler->send_room[i]) sampler->send_room[i] = 64;
        }
    }
    return 0;
}

int rmplr_sampler_note(RmplrSampler *sampler, int on, uint8_t note, uint8_t vel, int part) {
    uint32_t w, r, next;
    if (!sampler || sampler->in_audio) return -1;
    if (note > 127) return -1;
    if (part < 0 || part >= RMPLR_PARTS) part = 0;
    w = sampler->q_w;
    r = sampler->q_r;
    next = (w + 1) % RMPLR_CMD_QUEUE;
    if (next == r) {
        sampler->dropped_notes++;
        return -1;
    }
    sampler->q_on[w] = on ? 1 : 0;
    sampler->q_note[w] = note;
    sampler->q_vel[w] = vel;
    sampler->q_part[w] = (uint8_t)part;
    barrier();
    sampler->q_w = next;
    return 0;
}

static int part_blocked(const RmplrSampler *sampler, int part) {
    int i, any = 0;
    if (sampler->part_mute[part]) return 1;
    for (i = 0; i < RMPLR_PARTS; i++) if (sampler->part_solo[i]) any = 1;
    return any && !sampler->part_solo[part];
}

static void note_off(RmplrSampler *sampler, uint8_t note, int part) {
    int i;
    for (i = 0; i < RMPLR_VOICES; i++) {
        RmplrVoice *v = &sampler->voices[i];
        if (!v->active || v->note != note || v->part != (uint8_t)part) continue;
        if (v->release_at != UINT32_MAX) continue;
        if (v->play == RMPLR_PLAY_ONESHOT) continue;
        v->release_at = v->elapsed;
    }
}

static uint32_t mean_abs_step(const int16_t *pcm, uint32_t start, uint32_t end) {
    uint32_t i, n = 0, acc = 0, step;
    if (end <= start) return 0;
    step = (end - start) / 24u;
    if (step == 0) step = 1;
    for (i = start; i < end; i += step) {
        int32_t sample = pcm[i];
        if (sample < 0) sample = -sample;
        acc += (uint32_t)sample;
        n++;
    }
    return n ? acc / n : 0;
}

/* A loop with no loud window is the silent tail. A decay may end quieter than it began. */
static int loop_region_loud(const int16_t *pcm, uint32_t frames, uint32_t start, uint32_t end) {
    uint32_t win, i, peak = 1, loop_peak = 0;
    if (!pcm || end <= start || end > frames) return 0;
    win = frames / 12u;
    if (win < 8) win = frames;
    if (win > 512) win = 512;
    for (i = 0; i + win <= frames; i += win) {
        uint32_t level = mean_abs_step(pcm, i, i + win);
        if (level > peak) peak = level;
        if (i + win > start && i < end && level > loop_peak) loop_peak = level;
    }
    if (loop_peak == 0) loop_peak = mean_abs_step(pcm, start, end);
    return loop_peak * 8u >= peak;
}

/* The loud body after a short attack. A 40 ms grain repeats before the sample is heard. */
static void loud_body_loop(const int16_t *pcm, uint32_t frames, uint32_t rate,
                           uint32_t *start_out, uint32_t *end_out, uint32_t *xfade_out) {
    uint32_t win, i, peak = 1, thresh, lo, hi, attack, fade;
    if (rate < 8000) rate = 22050;
    if (frames < 16) {
        *start_out = 0;
        *end_out = frames;
        *xfade_out = 0;
        return;
    }
    win = rate / 50u;
    if (win < 8) win = 8;
    if (win > frames / 2u) win = frames / 2u;
    if (win > 512) win = 512;
    for (i = 0; i + win <= frames; i += win) {
        uint32_t level = mean_abs_step(pcm, i, i + win);
        if (level > peak) peak = level;
    }
    /* 2% of peak, not 20%. The higher cut ends the note while it is still ringing. */
    thresh = peak / 50u;
    if (thresh < 1) thresh = 1;
    lo = frames;
    hi = 0;
    for (i = 0; i + win <= frames; i += win) {
        if (mean_abs_step(pcm, i, i + win) >= thresh) {
            if (lo == frames) lo = i;
            hi = i + win;
        }
    }
    if (hi < lo + 16) {
        lo = 0;
        hi = frames;
    }
    attack = rate * 80u / 1000u;
    if (attack > (hi - lo) / 6u) attack = (hi - lo) / 6u;
    if (hi - lo < rate * 120u / 1000u && attack > (hi - lo) / 8u)
        attack = (hi - lo) / 8u;
    if (hi < lo + attack + 16) attack = 0;
    *start_out = lo + attack;
    *end_out = hi;
    if (*end_out > frames) *end_out = frames;
    if (*end_out < *start_out + 8) {
        *start_out = 0;
        *end_out = frames;
    }
    fade = (*end_out - *start_out) / 10u;
    if (fade > rate * 24u / 1000u) fade = rate * 24u / 1000u;
    if (fade * 2u >= *end_out - *start_out) fade = (*end_out - *start_out) / 4u;
    *xfade_out = fade;
}

static int patch_for_part(const RmplrSampler *sampler, int part) {
    int index = sampler->part_patch[part];
    if (index >= 0) return index;
    if (part == 0) return sampler->patch_index;
    return -1;
}

static void note_on(RmplrSampler *sampler, uint8_t note, uint8_t vel, int part) {
    const RmplrPatchRec *patch;
    const RmplrZoneRec *zone;
    const int16_t *pcm;
    int index;
    int i, victim = -1, free_voice = -1;
    uint32_t oldest = UINT32_MAX;
    RmplrVoice *voice;
    if (vel == 0) {
        note_off(sampler, note, part);
        return;
    }
    index = patch_for_part(sampler, part);
    if (!sampler->bank || index < 0 || index >= sampler->bank->count) return;
    patch = &sampler->bank->patches[index];
    zone = rmplr_zone_for(patch, note);
    if (!zone || !sampler->bank->pcm) return;
    pcm = sampler->bank->pcm + zone->pcm_offset;
    for (i = 0; i < RMPLR_VOICES; i++) {
        if (!sampler->voices[i].active) {
            free_voice = i;
            break;
        }
        if (sampler->voices[i].age < oldest) {
            oldest = sampler->voices[i].age;
            victim = i;
        }
    }
    i = free_voice >= 0 ? free_voice : victim;
    if (i < 0) return;
    if (part_blocked(sampler, part)) return;
    voice = &sampler->voices[i];
    rmplr_voice_clear(voice);
    voice->active = 1;
    voice->note = note;
    voice->part = (uint8_t)part;
    {
        int zone_i = rmplr_zone_index(patch, note);
        const RmplrLoopRec *loop = NULL;
        int play;
        int pitched;
        if (zone_i >= 0) loop = &sampler->bank->loops[index][zone_i];
        play = rmplr_zone_play(patch, loop);
        voice->play = (uint8_t)play;
        voice->oneshot = (uint8_t)(play == RMPLR_PLAY_ONESHOT);
        voice->looping = (uint8_t)(play == RMPLR_PLAY_LOOP);
        if (voice->looping) {
            int recorded = rmplr_loop_points_ok(loop, zone->pcm_frames) &&
                           loop_region_loud(pcm, zone->pcm_frames, loop->start, loop->end);
            if (recorded) {
                voice->loop_start = loop->start;
                voice->loop_end = loop->end;
                voice->xfade = loop->xfade;
            } else {
                /* A quiet-tail splice, or no splice, dies out under a held key.
                 * Loop the loud body instead of the fade. */
                loud_body_loop(pcm, zone->pcm_frames, sampler->bank_rate,
                               &voice->loop_start, &voice->loop_end, &voice->xfade);
            }
            if (voice->loop_end > voice->loop_start &&
                voice->xfade * 2u >= voice->loop_end - voice->loop_start)
                voice->xfade = (voice->loop_end - voice->loop_start) / 4u;
        }
        pitched = (int)note + sampler->part_tune[part];
        if (pitched < 0) pitched = 0;
        if (pitched > 127) pitched = 127;
        voice->pitch_note = (uint8_t)pitched;
    }
    voice->root = zone->root;
    voice->pcm = pcm;
    voice->frames = zone->pcm_frames;
    voice->speed_q16 = 65536;
    if (sampler->env_override[part]) {
        voice->attack = (uint32_t)sampler->env_attack[part] * sampler->bank_rate / 1000u;
        voice->decay = (uint32_t)sampler->env_decay[part] * sampler->bank_rate / 1000u;
        voice->release_samp = (uint32_t)sampler->env_release[part] * sampler->bank_rate / 1000u;
        voice->sustain = (int16_t)sampler->env_sustain[part];
    } else {
        voice->attack = (uint32_t)patch->attack_ms * sampler->bank_rate / 1000u;
        voice->decay = (uint32_t)patch->decay_ms * sampler->bank_rate / 1000u;
        voice->release_samp = (uint32_t)patch->release_ms * sampler->bank_rate / 1000u;
        voice->sustain = (int16_t)patch->sustain_q15;
    }
    voice->gain_q15 = zone->gain_q15;
    voice->level_q15 = patch->level_q15;
    voice->part_level_q15 = sampler->part_level[part] ? sampler->part_level[part] : (int16_t)RMPLR_Q15_ONE;
    voice->pan_q15 = sampler->part_pan[part];
    voice->vel_q15 = (int16_t)((vel * RMPLR_Q15_ONE) / 127);
    voice->age = ++sampler->age;
    voice->release_at = UINT32_MAX;
}

static void drain(RmplrSampler *sampler) {
    uint32_t r = sampler->q_r;
    uint32_t w = sampler->q_w;
    barrier();
    while (r != w) {
        if (sampler->q_on[r]) note_on(sampler, sampler->q_note[r], sampler->q_vel[r], sampler->q_part[r]);
        else note_off(sampler, sampler->q_note[r], sampler->q_part[r]);
        r = (r + 1) % RMPLR_CMD_QUEUE;
        if ((r % 8) == 0 && r != w) {
            /* Keep the consumer index moving so a full queue can drain. */
            sampler->q_r = r;
        }
    }
    barrier();
    sampler->q_r = r;
}

static int32_t clip16(int32_t y) {
    if (y > 32767) return 32767;
    if (y < -32768) return -32768;
    return y;
}

/* One shared delay. The dry mix stays dry. Room is two extra taps on that buffer. */
static int32_t delay_wet(RmplrSampler *sampler, int32_t send) {
    uint32_t pos;
    int32_t wet;
    int32_t fb;
    if (sampler->fx_mode != RMPLR_FX_DELAY && sampler->fx_mode != RMPLR_FX_ROOM)
        return 0;
    pos = sampler->fx_pos;
    wet = sampler->fx_buf[(pos - 1536u) & (RMPLR_FX_BUF - 1)];
    if (sampler->fx_mode == RMPLR_FX_ROOM) {
        wet += sampler->fx_buf[(pos - 768u) & (RMPLR_FX_BUF - 1)] / 2;
        wet += sampler->fx_buf[(pos - 384u) & (RMPLR_FX_BUF - 1)] / 3;
    }
    wet /= 2;
    fb = clip16(send + wet / 2);
    sampler->fx_buf[pos & (RMPLR_FX_BUF - 1)] = (int16_t)fb;
    sampler->fx_pos = (uint16_t)((pos + 1u) & (RMPLR_FX_BUF - 1));
    return wet;
}

static void render_voices(RmplrSampler *sampler, int32_t *dry_l, int32_t *dry_r, int32_t *send,
                          unsigned n, uint32_t out_rate, int stereo) {
    unsigned k;
    int v;
    int32_t temp[64];
    uint32_t rate = sampler->bank_rate ? sampler->bank_rate : out_rate;
    uint32_t play_rate = out_rate ? out_rate : 22050;
    for (k = 0; k < n; k++) {
        dry_l[k] = 0;
        if (dry_r) dry_r[k] = 0;
        if (send) send[k] = 0;
    }
    for (v = 0; v < RMPLR_VOICES; v++) {
        RmplrVoice *voice = &sampler->voices[v];
        int part;
        int send_amt = 0;
        if (!voice->active) continue;
        part = voice->part;
        if (part < 0 || part >= RMPLR_PARTS) part = 0;
        if (part_blocked(sampler, part)) continue;
        voice->part_level_q15 = sampler->part_level[part] ? sampler->part_level[part]
                                                          : (int16_t)RMPLR_Q15_ONE;
        voice->pan_q15 = sampler->part_pan[part];
        if (voice->speed_q16 == 65536 || voice->elapsed == 0) {
            voice->speed_q16 = rmplr_speed_q16(voice->pitch_note, voice->root, rate, play_rate);
        }
        for (k = 0; k < n; k++) temp[k] = 0;
        rmplr_voice_render(voice, temp, n);
        if (sampler->fx_mode == RMPLR_FX_DELAY) send_amt = sampler->send_delay[part];
        else if (sampler->fx_mode == RMPLR_FX_ROOM) send_amt = sampler->send_room[part];
        for (k = 0; k < n; k++) {
            if (!stereo) {
                dry_l[k] += temp[k];
            } else {
                int32_t pan = voice->pan_q15;
                int32_t lg = pan <= 0 ? RMPLR_Q15_ONE : RMPLR_Q15_ONE - pan;
                int32_t rg = pan >= 0 ? RMPLR_Q15_ONE : RMPLR_Q15_ONE + pan;
                dry_l[k] += rmplr_mul_q15(temp[k], lg);
                dry_r[k] += rmplr_mul_q15(temp[k], rg);
            }
            if (send && send_amt)
                send[k] += rmplr_mul_div_i(temp[k], send_amt, 127);
        }
    }
}

void rmplr_sampler_render(RmplrSampler *sampler, int16_t *out, unsigned frames, uint32_t out_rate) {
    unsigned i;
    if (!sampler || !out || frames == 0) return;
    sampler->in_audio = 1;
    drain(sampler);
    for (i = 0; i < frames; ) {
        unsigned n = frames - i;
        unsigned k;
        int32_t dry[64];
        int32_t send[64];
        if (n > 64) n = 64;
        render_voices(sampler, dry, NULL, send, n, out_rate, 0);
        for (k = 0; k < n; k++)
            out[i + k] = (int16_t)clip16(dry[k] + delay_wet(sampler, send[k]));
        i += n;
    }
    sampler->in_audio = 0;
}

void rmplr_sampler_render_stereo(RmplrSampler *sampler, int16_t *lr, unsigned frames, uint32_t out_rate) {
    unsigned i;
    if (!sampler || !lr || frames == 0) return;
    sampler->in_audio = 1;
    drain(sampler);
    for (i = 0; i < frames; ) {
        unsigned n = frames - i;
        unsigned k;
        int32_t left[64], right[64], send[64];
        if (n > 64) n = 64;
        render_voices(sampler, left, right, send, n, out_rate, 1);
        for (k = 0; k < n; k++) {
            int32_t wet = delay_wet(sampler, send[k]);
            lr[(i + k) * 2] = (int16_t)clip16(left[k] + wet);
            lr[(i + k) * 2 + 1] = (int16_t)clip16(right[k] + wet);
        }
        i += n;
    }
    sampler->in_audio = 0;
}
