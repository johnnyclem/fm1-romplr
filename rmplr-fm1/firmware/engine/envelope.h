#ifndef RMPLR_ENVELOPE_H
#define RMPLR_ENVELOPE_H

#include <stdint.h>

#define RMPLR_Q15_ONE 32767

/* Amplitude for one voice at `frame` samples after note-on.
 * release_at == UINT32_MAX means the note is still held.
 * Returns 0 and sets *dead when the voice has finished. */
int16_t rmplr_envelope(uint32_t frame, uint32_t attack, uint32_t decay,
                       int16_t sustain, uint32_t release_at, uint32_t release_samp,
                       int oneshot, int *dead);

/* Q16 step per output frame. 65536 plays the sample at its native rate
 * when bank_rate == out_rate and note == root. */
uint32_t rmplr_speed_q16(int note, int root, uint32_t bank_rate, uint32_t out_rate);

#endif
