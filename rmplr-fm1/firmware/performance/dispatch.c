#include "dispatch.h"

static uint8_t held_part[128];
static uint8_t held_on[128];

static int patch_of(const RmplrApp *app, int part) {
    if (part >= 0 && part < RMPLR_PARTS && app->part_patch[part] >= 0)
        return app->part_patch[part];
    if (part == 0) return app->sampler.patch_index;
    return -1;
}

static uint32_t clock_rate(const RmplrApp *app) {
    return app->sampler.bank_rate ? app->sampler.bank_rate : 22050u;
}

int rmplr_dispatch_part(RmplrApp *app, int on, uint8_t note, uint8_t vel, int part, int src) {
    int patch;
    int live;
    int shift = 0;
    uint8_t played;
    uint8_t played_vel;
    uint8_t key = note;
    if (!app || app->sampler.in_audio) return -1;
    if (note > 127) return -1;
    if (part < 0 || part >= RMPLR_PARTS) part = 0;
    if (src == RMPLR_SRC_KEY && !on && held_on[note])
        part = held_part[note];
    if (src == RMPLR_SRC_KEY && app->arp.enabled[part]) {
        rmplr_arp_key_part(&app->arp, part, note, on && vel > 0);
        return 0;
    }
    played = note;
    played_vel = vel;
    live = src == RMPLR_SRC_KEY || src == RMPLR_SRC_ARP;
    if (live && !rmplr_fx_apply(&app->fx, part, on && vel > 0, &played, &played_vel, &shift))
        return 0;
    if ((live || src == RMPLR_SRC_ECHO) && app->seq.recording && app->seq.playing) {
        uint32_t when = app->clock;
        if (shift >= 0) when += (uint32_t)shift;
        else if (when >= (uint32_t)(-shift)) when -= (uint32_t)(-shift);
        if (live && on && vel > 0)
            rmplr_seq_capture(&app->seq, part, played, played_vel);
        rmplr_seq_loop_write(&app->seq, part, on && played_vel > 0, played, played_vel, when,
                             (uint8_t)src);
    }
    patch = patch_of(app, part);
    if (patch >= 0 || app->sampler.patch_index >= 0)
        rmplr_sampler_note(&app->sampler, on && played_vel > 0, played, played_vel, part);
    rmplr_rec_log(&app->rec, app->clock, on && played_vel > 0 ? RMPLR_EV_ON : RMPLR_EV_OFF,
                  played, played_vel, (uint8_t)part, patch >= 0 ? (uint16_t)patch : 0);
    if (live && on && vel > 0 && app->fx.mode == RMPLR_FX_ECHO) {
        unsigned step = rmplr_seq_step_samples(&app->seq, clock_rate(app));
        rmplr_fx_echo(&app->fx, app->clock, step, part, played, played_vel);
    }
    if (live && on && vel > 0)
        rmplr_fx_ratchet(&app->fx, app->clock, rmplr_seq_step_samples(&app->seq, clock_rate(app)),
                         part, played, played_vel);
    if (src == RMPLR_SRC_KEY && on && vel > 0) {
        held_part[key] = (uint8_t)part;
        held_on[key] = 1;
    } else if (src == RMPLR_SRC_KEY && !on) {
        held_on[key] = 0;
    }
    return 0;
}

int rmplr_dispatch_note(RmplrApp *app, int on, uint8_t note, uint8_t vel) {
    if (!app) return -1;
    return rmplr_dispatch_part(app, on, note, vel, app->part, RMPLR_SRC_KEY);
}

static void play_trigs(RmplrApp *app, const RmplrTrig *tr, int n, int src) {
    int i;
    for (i = 0; i < n; i++)
        rmplr_dispatch_part(app, tr[i].on, tr[i].note, tr[i].vel, tr[i].part, src);
}

static void play_loop(RmplrApp *app, const RmplrTrig *tr, int n) {
    int i;
    for (i = 0; i < n; i++)
        rmplr_sampler_note(&app->sampler, tr[i].on, tr[i].note, tr[i].vel, tr[i].part);
}

void rmplr_seq_poll(RmplrApp *app) {
    int guard = 0;
    RmplrTrig tr[16];
    int running;
    uint32_t rate;
    if (!app || app->sampler.in_audio) return;
    rate = clock_rate(app);
    running = app->seq.playing || app->arp.on;
    while (running && rmplr_seq_due(&app->seq, 1, app->clock, rate) && guard++ < 8) {
        if (app->seq.playing)
            play_trigs(app, tr, rmplr_seq_fire(&app->seq, tr, 8), RMPLR_SRC_SEQ);
    }
    if (app->arp.on || app->arp.enabled[0] || app->arp.enabled[1] ||
        app->arp.enabled[2] || app->arp.enabled[3])
        play_trigs(app, tr, rmplr_arp_poll(&app->arp, app->clock, rate, app->seq.bpm, tr, 16),
                   RMPLR_SRC_ARP);
    if (app->seq.playing)
        play_loop(app, tr, rmplr_seq_loop_poll(&app->seq, app->clock, tr, 16));
    play_trigs(app, tr, rmplr_fx_poll(&app->fx, app->clock, tr, 8), RMPLR_SRC_ECHO);
}
