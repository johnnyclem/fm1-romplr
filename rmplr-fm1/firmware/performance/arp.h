#ifndef RMPLR_ARP_H
#define RMPLR_ARP_H

#include "sequencer.h"

/* Per-part arpeggio. Generated notes are ordinary trigs, so the looper
 * records them and the voice engine plays them back with the arp off.
 */

enum {
    RMPLR_ARP_UP = 0,
    RMPLR_ARP_DOWN = 1,
    RMPLR_ARP_UPDOWN = 2,
    RMPLR_ARP_RANDOM = 3,
    RMPLR_ARP_PLAYED = 4
};

typedef struct RmplrArp {
    int on;                 /* set while any part is enabled; HOME clears the focus */
    int focus;
    uint32_t rng;
    uint8_t enabled[4];
    uint8_t pattern[4];     /* RMPLR_ARP_* */
    uint8_t rate[4];        /* 0=1/4, 1=1/8, 2=1/16, 3=1/32 */
    uint8_t octaves[4];     /* 1..3 */
    uint8_t gate[4];        /* percent of the step */
    uint8_t latch[4];
    uint8_t swing[4];       /* 0..50, delay on odd steps */
    uint8_t down[4][16];
    uint8_t played[4][16];
    uint8_t played_n[4];
    uint8_t played_vel[4][16];
    int cursor[4];
    int dir[4];
    uint8_t sounding[4];
    uint8_t busy[4];
    uint32_t next_clock[4];
    uint32_t off_clock[4];
} RmplrArp;

void rmplr_arp_init(RmplrArp *arp);
void rmplr_arp_key(RmplrArp *arp, int note, int down);
void rmplr_arp_key_part(RmplrArp *arp, int part, int note, int down);
int rmplr_arp_held(const RmplrArp *arp);
const char *rmplr_arp_pattern_name(int pattern);
unsigned rmplr_arp_step_samples(const RmplrArp *arp, int part, uint32_t rate, int bpm);

/* Previous note off, then the next ordered note on. */
int rmplr_arp_fire(RmplrArp *arp, int part, RmplrTrig *out, int cap);

/* Due parts, including a gate note-off before the next step. */
int rmplr_arp_poll(RmplrArp *arp, uint32_t clock, uint32_t rate, int bpm,
                   RmplrTrig *out, int cap);

/* Turns that part's arp off and returns a note-off when one was sounding. */
int rmplr_arp_stop(RmplrArp *arp, int part, RmplrTrig *out, int cap);

#endif
