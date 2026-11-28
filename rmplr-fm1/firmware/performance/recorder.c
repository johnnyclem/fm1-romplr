#include "recorder.h"

#include <string.h>
#ifndef RMPLR_DEVICE
#include <stdio.h>
#endif

void rmplr_rec_init(RmplrRecorder *rec) {
    memset(rec, 0, sizeof *rec);
}

void rmplr_rec_arm(RmplrRecorder *rec, int overdub) {
    rec->armed = 1;
    rec->dropped_take = 0;
    if (!overdub) rec->take_count = 0;
}

void rmplr_rec_stop(RmplrRecorder *rec) {
    rec->armed = 0;
}

void rmplr_rec_log(RmplrRecorder *rec, uint32_t clock, uint8_t kind, uint8_t note,
                   uint8_t vel, uint8_t part, uint16_t patch) {
    RmplrEvent ev;
    ev.clock = clock;
    ev.kind = kind;
    ev.note = note;
    ev.vel = vel;
    ev.part = part;
    ev.patch = patch;
    rec->ring[rec->ring_pos] = ev;
    rec->ring_pos = (uint16_t)((rec->ring_pos + 1) % RMPLR_REC_CAP);
    if (rec->ring_count < RMPLR_REC_CAP) rec->ring_count++;
    if (!rec->armed) return;
    if (rec->take_count >= RMPLR_REC_CAP) {
        rec->dropped_take++;
        return;
    }
    rec->take[rec->take_count++] = ev;
}

int rmplr_rec_retrospective(RmplrRecorder *rec) {
    uint16_t n = rec->ring_count;
    uint16_t start;
    uint16_t i;
    if (n == 0) {
        rec->take_count = 0;
        return 0;
    }
    start = (uint16_t)((rec->ring_pos + RMPLR_REC_CAP - n) % RMPLR_REC_CAP);
    for (i = 0; i < n; i++) {
        rec->take[i] = rec->ring[(start + i) % RMPLR_REC_CAP];
    }
    rec->take_count = n;
    rec->armed = 0;
    return n;
}

#ifndef RMPLR_DEVICE
static void wr_u16(FILE *f, unsigned v) {
    uint8_t b[2] = { (uint8_t)(v >> 8), (uint8_t)v };
    fwrite(b, 1, 2, f);
}

static void wr_u32(FILE *f, unsigned v) {
    uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
    fwrite(b, 1, 4, f);
}

static int vlq(uint8_t *dst, unsigned n) {
    uint8_t tmp[5];
    int i = 0, j;
    tmp[i++] = (uint8_t)(n & 0x7f);
    n >>= 7;
    while (n) {
        tmp[i++] = (uint8_t)((n & 0x7f) | 0x80);
        n >>= 7;
    }
    for (j = 0; j < i; j++) dst[j] = tmp[i - 1 - j];
    return i;
}

int rmplr_rec_write_smf(const RmplrRecorder *rec, const char *path, int bpm, int quantize_ticks) {
    FILE *f;
    uint8_t track[RMPLR_REC_CAP * 8 + 32];
    unsigned len = 0;
    unsigned last = 0;
    unsigned tempo;
    uint16_t i;
    const unsigned ppq = 480;
    const unsigned rate = 22050;
    if (!rec || bpm < 1 || bpm > 400) return -1;
    f = fopen(path, "wb");
    if (!f) return -1;
    tempo = (unsigned)(60000000 / bpm);
    track[len++] = 0x00;
    track[len++] = 0xff;
    track[len++] = 0x51;
    track[len++] = 0x03;
    track[len++] = (uint8_t)(tempo >> 16);
    track[len++] = (uint8_t)(tempo >> 8);
    track[len++] = (uint8_t)tempo;
    for (i = 0; i < rec->take_count; i++) {
        const RmplrEvent *ev = &rec->take[i];
        unsigned tick, delta;
        uint8_t msg[3];
        int nbytes;
        uint8_t vbuf[5];
        int vn, k;
        if (ev->kind != RMPLR_EV_ON && ev->kind != RMPLR_EV_OFF) continue;
        tick = (unsigned)((uint64_t)ev->clock * (unsigned)bpm * ppq / (rate * 60u));
        if (quantize_ticks > 0) {
            unsigned q = (unsigned)quantize_ticks;
            tick = ((tick + q / 2) / q) * q;
        }
        if (tick < last) tick = last;
        delta = tick - last;
        last = tick;
        vn = vlq(vbuf, delta);
        msg[0] = (uint8_t)((ev->kind == RMPLR_EV_ON && ev->vel > 0 ? 0x90 : 0x80) | (ev->part & 0x0f));
        msg[1] = ev->note & 0x7f;
        msg[2] = ev->kind == RMPLR_EV_ON ? (ev->vel & 0x7f) : 0;
        nbytes = vn + 3;
        if (len + (unsigned)nbytes + 4 >= sizeof track) break;
        for (k = 0; k < vn; k++) track[len++] = vbuf[k];
        track[len++] = msg[0];
        track[len++] = msg[1];
        track[len++] = msg[2];
    }
    if (len + 4 < sizeof track) {
        track[len++] = 0x00;
        track[len++] = 0xff;
        track[len++] = 0x2f;
        track[len++] = 0x00;
    }
    fwrite("MThd", 1, 4, f);
    wr_u32(f, 6);
    wr_u16(f, 0);
    wr_u16(f, 1);
    wr_u16(f, ppq);
    fwrite("MTrk", 1, 4, f);
    wr_u32(f, len);
    fwrite(track, 1, len, f);
    fclose(f);
    return 0;
}
#endif
