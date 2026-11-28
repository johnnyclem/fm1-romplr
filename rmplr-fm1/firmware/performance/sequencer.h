#ifndef RMPLR_SEQUENCER_H
#define RMPLR_SEQUENCER_H

#include <stdint.h>

/* Four tracks, one per instrument. The step grid is the 16th-note editor.
 * The loop is a MIDI performance take: timestamp, note, velocity, duration,
 * and source. Playback posts notes on the control thread. It does not render
 * audio and it does not write the recorder.
 */

#define RMPLR_SEQ_STEPS 16
#define RMPLR_SEQ_TRACKS 4
#define RMPLR_LOOP_CAP 48

enum {
    RMPLR_LEV_FRESH = 1
};

typedef struct RmplrStep {
    uint8_t on;
    uint8_t note;
    uint8_t vel;
} RmplrStep;

typedef struct RmplrTrig {
    uint8_t on;
    uint8_t note;
    uint8_t vel;
    uint8_t part;
} RmplrTrig;

typedef struct RmplrLoopEv {
    uint32_t tick;
    uint16_t dur;
    uint8_t note;
    uint8_t vel;
    uint8_t source;
    uint8_t flags;
} RmplrLoopEv;

typedef struct RmplrLoopTrack {
    RmplrLoopEv ev[RMPLR_LOOP_CAP];
    RmplrLoopEv undo[RMPLR_LOOP_CAP];
    uint8_t count;
    uint8_t undo_count;
    uint8_t confirm;
    uint8_t open_n;
    uint8_t open_i[8];
} RmplrLoopTrack;

typedef struct RmplrSeq {
    RmplrStep step[RMPLR_SEQ_TRACKS][RMPLR_SEQ_STEPS];
    int playing;
    int recording;     /* live notes write the focused part */
    int bars;          /* step grid length hint, 1..16 */
    int bpm;
    int active_step;
    uint32_t next_clock;
    uint8_t held_note[RMPLR_SEQ_TRACKS];
    uint8_t held_mask;
    int loop_bars;     /* 1, 2, 4, 8, or 16. Default 4. */
    int loop_locked;   /* first record pass fixes the length */
    uint32_t loop_len; /* output samples */
    uint32_t loop_origin;
    uint32_t loop_seen;
    uint32_t playhead;
    int loop_kick;     /* fire tick 0 once when transport starts */
    RmplrLoopTrack loop_track[RMPLR_SEQ_TRACKS];
} RmplrSeq;

void rmplr_seq_init(RmplrSeq *seq);
unsigned rmplr_seq_step_samples(const RmplrSeq *seq, uint32_t rate);

/* One 16th, if `clock` has reached it. Shared by the looper and the arp. */
int rmplr_seq_due(RmplrSeq *seq, int running, uint32_t clock, uint32_t rate);

/* Note-offs for the previous step, then note-ons for `active_step`.
 * A track that already holds loop events is left to the loop. */
int rmplr_seq_fire(RmplrSeq *seq, RmplrTrig *out, int cap);

/* Note-offs for whatever the step grid is still holding. Clears the mask. */
int rmplr_seq_release(RmplrSeq *seq, RmplrTrig *out, int cap);

/* Write or toggle the current step on one track. Step -1 stores on step 0. */
void rmplr_seq_capture(RmplrSeq *seq, int part, uint8_t note, uint8_t vel);

/* 0 when `bars` is 1, 2, 4, 8, or 16 and the length is not locked yet. */
int rmplr_seq_set_bars(RmplrSeq *seq, int bars);
uint32_t rmplr_seq_loop_samples(const RmplrSeq *seq, uint32_t rate);

/* Snapshot this part for undo and lock the length on the first pass. */
void rmplr_seq_loop_begin(RmplrSeq *seq, int part, uint32_t rate, uint32_t clock);

/* Append a note. A later off closes the matching on. A full track drops the
 * event and still returns. Fresh events do not replay until the loop wraps. */
void rmplr_seq_loop_write(RmplrSeq *seq, int part, int on, uint8_t note, uint8_t vel,
                          uint32_t clock, uint8_t source);

/* Events whose tick the playhead just crossed. Does not record. */
int rmplr_seq_loop_poll(RmplrSeq *seq, uint32_t clock, RmplrTrig *out, int cap);

/* Note-offs for loop notes that are still sounding. */
int rmplr_seq_loop_release(RmplrSeq *seq, RmplrTrig *out, int cap);

/* Restore the snapshot taken at the last record pass. */
void rmplr_seq_loop_undo(RmplrSeq *seq, int part);

/* First call arms confirmation. The next call erases the part. */
int rmplr_seq_loop_clear(RmplrSeq *seq, int part);

/* Packed performance. The buffer must be at least the returned size.
 * Returns the byte count, or -1 when it does not fit. */
int rmplr_seq_export(const RmplrSeq *seq, const int part_patch[4], uint8_t *dst, int cap);
int rmplr_seq_import(RmplrSeq *seq, int part_patch[4], const uint8_t *src, int len);

#endif
