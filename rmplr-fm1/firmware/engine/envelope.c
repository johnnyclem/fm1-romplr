#include "envelope.h"
#include "mul.h"

#include <stddef.h>

/* round(2^(n/12) * 65536) for n = 0..11 */
static const uint32_t k_semi_q16[12] = {
    65536, 69433, 73562, 77936, 82570, 87480,
    92682, 98193, 104032, 110218, 116772, 123715
};

int16_t rmplr_envelope(uint32_t frame, uint32_t attack, uint32_t decay,
                       int16_t sustain, uint32_t release_at, uint32_t release_samp,
                       int oneshot, int *dead) {
    int32_t amp;
    if (dead) *dead = 0;
    if (sustain < 0) sustain = 0;
    if (attack > 0 && frame < attack) {
        amp = (int32_t)rmplr_mul_div_u(frame, RMPLR_Q15_ONE, attack);
    } else if (decay > 0 && frame < attack + decay) {
        uint32_t d = frame - attack;
        int32_t drop = rmplr_mul_div_i(RMPLR_Q15_ONE - sustain, (int32_t)d, (int32_t)decay);
        amp = RMPLR_Q15_ONE - drop;
    } else {
        amp = sustain;
    }
    if (amp < 0) amp = 0;
    if (amp > RMPLR_Q15_ONE) amp = RMPLR_Q15_ONE;
    if (!oneshot && release_at != UINT32_MAX && frame >= release_at) {
        uint32_t rel = frame - release_at;
        if (release_samp == 0 || rel >= release_samp) {
            if (dead) *dead = 1;
            return 0;
        }
        amp = rmplr_mul_div_i(amp, (int32_t)(release_samp - rel), (int32_t)release_samp);
    }
    return (int16_t)amp;
}

uint32_t rmplr_speed_q16(int note, int root, uint32_t bank_rate, uint32_t out_rate) {
    int semi = note - root;
    int neg = semi < 0;
    uint32_t ratio;
    uint64_t speed;
    if (out_rate == 0 || bank_rate == 0) return 65536;
    if (neg) semi = -semi;
    if (semi > 127) semi = 127;
    ratio = k_semi_q16[semi % 12] << (semi / 12);
    if (neg) {
        if (ratio == 0) return 1;
        ratio = rmplr_mul_div_u(65536u, 65536u, ratio);
    }
    speed = rmplr_mul_div_u(ratio, bank_rate, out_rate);
    if (speed == 0) speed = 1;
    if (speed > 0x00ffffffu) speed = 0x00ffffffu;
    return (uint32_t)speed;
}
