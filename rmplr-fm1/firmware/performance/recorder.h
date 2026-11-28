#ifndef RMPLR_RECORDER_H
#define RMPLR_RECORDER_H

#include <stdint.h>

/* Bounded MIDI log. The audio callback never touches this.
 * The retrospective ring keeps the latest events even when a take is stopped.
 * A full take drops new take events and still lets notes reach the sampler.
 */

#define RMPLR_REC_CAP 512

enum {
    RMPLR_EV_OFF = 0,
    RMPLR_EV_ON = 1,
    RMPLR_EV_PROGRAM = 2
};

typedef struct RmplrEvent {
    uint32_t clock;
    uint8_t kind;
    uint8_t note;
    uint8_t vel;
    uint8_t part;
    uint16_t patch;
} RmplrEvent;

typedef struct RmplrRecorder {
    RmplrEvent ring[RMPLR_REC_CAP];
    uint16_t ring_pos;
    uint16_t ring_count;
    RmplrEvent take[RMPLR_REC_CAP];
    uint16_t take_count;
    int armed;
    uint32_t dropped_take;
} RmplrRecorder;

void rmplr_rec_init(RmplrRecorder *rec);
void rmplr_rec_arm(RmplrRecorder *rec, int overdub);
void rmplr_rec_stop(RmplrRecorder *rec);
void rmplr_rec_log(RmplrRecorder *rec, uint32_t clock, uint8_t kind, uint8_t note,
                   uint8_t vel, uint8_t part, uint16_t patch);
int rmplr_rec_retrospective(RmplrRecorder *rec);
int rmplr_rec_write_smf(const RmplrRecorder *rec, const char *path, int bpm, int quantize_ticks);

#endif
