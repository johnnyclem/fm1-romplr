#include "mul.h"

/* The product is consumed before this function returns, so a 16-bit load in
 * the caller cannot sit in the multiply's shadow. */

__attribute__((noinline))
int32_t rmplr_mul_q15(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 15);
}

__attribute__((noinline))
int32_t rmplr_mul_q16(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 16);
}

__attribute__((noinline))
static void mul_wide(uint32_t a, uint32_t b, uint32_t *lo, uint32_t *hi) {
    uint64_t p = (uint64_t)a * b;
    *lo = (uint32_t)p;
    *hi = (uint32_t)(p >> 32);
}

/* 64/32 division with a 32-bit quotient. Divisors used by the engine are below
 * 2^31, and the quotient fits in 32 bits. Toward zero, same as C unsigned /. */
__attribute__((noinline))
static uint32_t div64_32(uint32_t hi, uint32_t lo, uint32_t d) {
    uint32_t q = 0;
    uint32_t r = hi;
    int i;
    if (d == 0) return 0;
    if (hi >= d) return 0xffffffffu;
    for (i = 31; i >= 0; i--) {
        uint32_t bit = (lo >> i) & 1u;
        if (r > 0x7fffffffu) {
            r = (r << 1) | bit;
            r -= d;
            q |= 1u << i;
        } else {
            r = (r << 1) | bit;
            if (r >= d) {
                r -= d;
                q |= 1u << i;
            }
        }
    }
    return q;
}

__attribute__((noinline))
uint32_t rmplr_mul_div_u(uint32_t a, uint32_t b, uint32_t d) {
    uint32_t lo, hi;
    if (d == 0) return 0;
    mul_wide(a, b, &lo, &hi);
    return div64_32(hi, lo, d);
}

__attribute__((noinline))
int32_t rmplr_mul_div_i(int32_t a, int32_t b, int32_t d) {
    int neg = 0;
    uint32_t q;
    if (d == 0) return 0;
    if (a < 0) { neg ^= 1; a = -a; }
    if (b < 0) { neg ^= 1; b = -b; }
    if (d < 0) { neg ^= 1; d = -d; }
    q = rmplr_mul_div_u((uint32_t)a, (uint32_t)b, (uint32_t)d);
    return neg ? -(int32_t)q : (int32_t)q;
}

__attribute__((noinline))
int32_t rmplr_apply_master(int32_t sample, uint32_t master_q12) {
    int32_t s = sample << 8;
    return (int32_t)(((int64_t)s * (int32_t)master_q12) >> 12);
}
