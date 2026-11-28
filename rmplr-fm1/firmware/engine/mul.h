#ifndef RMPLR_MUL_H
#define RMPLR_MUL_H

#include <stdint.h>

/* 32x32->64 products stay in these functions. On pi32v2 at 360 MHz an inlined
 * product beside a 16-bit load can corrupt a register (felucca-bsp docs/CPU.md). */

int32_t rmplr_mul_q15(int32_t a, int32_t b);
int32_t rmplr_mul_q16(int32_t a, int32_t b);
int32_t rmplr_mul_div_i(int32_t a, int32_t b, int32_t d);
uint32_t rmplr_mul_div_u(uint32_t a, uint32_t b, uint32_t d);
int32_t rmplr_apply_master(int32_t sample, uint32_t master_q12);

#endif
