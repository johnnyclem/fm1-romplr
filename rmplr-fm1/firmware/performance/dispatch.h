#ifndef RMPLR_DISPATCH_H
#define RMPLR_DISPATCH_H

#include "../ui/model.h"

enum {
    RMPLR_SRC_KEY = 0,
    RMPLR_SRC_ARP = 1,
    RMPLR_SRC_SEQ = 2,
    RMPLR_SRC_ECHO = 3
};

/* Control thread only. Posts a sampler command when that part has a patch,
 * and always appends the MIDI log. A full take does not block the note.
 * src is RMPLR_SRC_*: keys feed the arp, the arp and the keys can record,
 * sequence and echo notes do not record again. */
int rmplr_dispatch_note(RmplrApp *app, int on, uint8_t note, uint8_t vel);
int rmplr_dispatch_part(RmplrApp *app, int on, uint8_t note, uint8_t vel, int part, int src);

/* Advances the looper, the arp, and the MIDI echo from the sample clock.
 * Not called by the audio callback. */
void rmplr_seq_poll(RmplrApp *app);

#endif
