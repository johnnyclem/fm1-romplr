/* RmPLR device UI. This file is compiled into fm1-base's unity build, after gfx.c,
 * so cv_text, lcd_fill and ann_say are in scope. Notes are posted from app_frame.
 * app_render only mixes and scales. */
#include "fw/engine/mul.h"
#include "fw/engine/sampler.h"
#include "fw/library/categories.h"
#include "fw/library/sets.h"
#include "fw/performance/arp.h"
#include "fw/performance/fx.h"
#include "fw/performance/recorder.h"
#include "fw/performance/sequencer.h"

#include <string.h>

extern const uint8_t rmplr_bank_blob[];
extern const uint8_t rmplr_bank_blob_end[];

#define RMPLR_CATS 16

static const char *const VIEWS[] = {"HOME", "ARP", "SEQ", "REC"};
static const char *const PARTS[] = {"SYNTH", "BASS", "CHORD", "LEAD"};

typedef struct {
    RmplrBank bank;
    RmplrSampler sampler;
    RmplrRecorder rec;
    RmplrSeq seq;
    RmplrArp arp;
    RmplrFx fx;
    int part_patch[RMPLR_PARTS];
    RmplrSet set;
    RmplrPoolItem pool[RMPLR_PATCH_MAX];
    int pool_n;
    int has_set;
    int patch;
    int part;
    int octave;
    int view;
    int home_detail;
    int cat_i; /* -1 is every patch */
    int ncats;
    char cats[RMPLR_CATS][RMPLR_CAT_LEN];
    uint32_t rng;
    volatile uint32_t clock;
    volatile int silent;
    uint32_t keys;
    uint32_t btn;
    char msg0[24];
    char msg1[24];
    uint32_t msg_until;
    int redraw;
} App;

static App g;

static void copy_cap(char *dst, int cap, const char *src) {
    int i = 0;
    if (!dst || cap <= 0) return;
    if (!src) src = "";
    while (src[i] && i + 1 < cap) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

static void put_u(char *dst, int cap, unsigned v) {
    char t[12];
    int n = 0, i = 0;
    if (!dst || cap <= 0) return;
    if (v == 0) {
        copy_cap(dst, cap, "0");
        return;
    }
    while (v && n < 11) {
        t[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (n && i + 1 < cap) dst[i++] = t[--n];
    dst[i] = 0;
}

static void put_i(char *dst, int cap, int v) {
    if (v < 0) {
        if (cap > 1) {
            dst[0] = '-';
            put_u(dst + 1, cap - 1, (unsigned)(-v));
        }
        return;
    }
    put_u(dst, cap, (unsigned)v);
}

static const char *cat_now(void) {
    if (g.cat_i < 0 || g.cat_i >= g.ncats) return NULL;
    return g.cats[g.cat_i];
}

static void add_cat(const char *cat) {
    int i;
    if (!cat || !cat[0] || g.ncats >= RMPLR_CATS) return;
    for (i = 0; i < g.ncats; i++) {
        if (strcmp(g.cats[i], cat) == 0) return;
    }
    copy_cap(g.cats[g.ncats], RMPLR_CAT_LEN, cat);
    g.ncats++;
}

static void focus(int index) {
    if (rmplr_sampler_commit(&g.sampler, &g.bank, index) == 0) {
        g.patch = index;
        if (g.part >= 0 && g.part < RMPLR_PARTS) {
            g.part_patch[g.part] = index;
            rmplr_sampler_set_part(&g.sampler, g.part, index);
        }
    }
    g.redraw = 1;
}

static void fill_pool(void) {
    int i;
    g.pool_n = g.bank.count;
    g.ncats = 0;
    g.cat_i = -1;
    for (i = 0; i < g.pool_n && i < RMPLR_PATCH_MAX; i++) {
        char cat[RMPLR_CAT_LEN];
        g.pool[i].id = g.bank.patches[i].id;
        g.pool[i].role = (uint8_t)rmplr_role_of(g.bank.patches[i].id);
        g.pool[i].local_index = (int16_t)i;
        cat[0] = 0;
        rmplr_category_of(g.bank.patches[i].id, cat, (int)sizeof cat);
        add_cat(cat);
    }
}

static uint8_t held_part[128];
static uint8_t held_on[128];

/* src: 0 key, 1 arp, 2 sequence, 3 echo. Keys feed that part's arp.
 * Generated arp notes are what the loop stores. */
static void sound_note(int on, int note, int vel, int part, int src) {
    int patch;
    int live;
    int shift = 0;
    uint8_t played;
    uint8_t played_vel;
    uint8_t key;
    if (note < 0 || note > 127) return;
    if (part < 0 || part >= RMPLR_PARTS) part = 0;
    key = (uint8_t)note;
    if (src == 0 && !on && held_on[note])
        part = held_part[note];
    if (src == 0 && g.arp.enabled[part]) {
        rmplr_arp_key_part(&g.arp, part, note, on && vel > 0);
        return;
    }
    played = (uint8_t)note;
    played_vel = (uint8_t)vel;
    live = src == 0 || src == 1;
    if (live && !rmplr_fx_apply(&g.fx, part, on && vel > 0, &played, &played_vel, &shift))
        return;
    if ((live || src == 3) && g.seq.recording && g.seq.playing) {
        uint32_t when = g.clock;
        if (shift >= 0) when += (uint32_t)shift;
        else if (when >= (uint32_t)(-shift)) when -= (uint32_t)(-shift);
        if (live && on && vel > 0)
            rmplr_seq_capture(&g.seq, part, played, played_vel);
        rmplr_seq_loop_write(&g.seq, part, on && played_vel > 0, played, played_vel, when,
                             (uint8_t)src);
    }
    rmplr_sampler_note(&g.sampler, on && played_vel > 0, played, played_vel, part);
    note = played;
    vel = played_vel;
    patch = g.part_patch[part] >= 0 ? g.part_patch[part] : g.patch;
    rmplr_rec_log(&g.rec, g.clock, on && vel > 0 ? RMPLR_EV_ON : RMPLR_EV_OFF,
                  (uint8_t)note, (uint8_t)vel, (uint8_t)part,
                  patch >= 0 ? (uint16_t)patch : 0);
    if (on && vel > 0)
        plat_midi_send(0x09u | (0x90u << 8) | ((uint32_t)note << 16) | ((uint32_t)vel << 24), TO_USB);
    else
        plat_midi_send(0x08u | (0x80u << 8) | ((uint32_t)note << 16), TO_USB);
    if (live && on && vel > 0 && g.fx.mode == RMPLR_FX_ECHO)
        rmplr_fx_echo(&g.fx, g.clock, rmplr_seq_step_samples(&g.seq, 44100u), part,
                      (uint8_t)note, (uint8_t)vel);
    if (live && on && vel > 0)
        rmplr_fx_ratchet(&g.fx, g.clock, rmplr_seq_step_samples(&g.seq, 44100u), part,
                         (uint8_t)note, (uint8_t)vel);
    if (src == 0 && on && vel > 0) {
        held_part[key] = (uint8_t)part;
        held_on[key] = 1;
    } else if (src == 0 && !on) {
        held_on[key] = 0;
    }
}

static void note_event(int on, int note, int vel) {
    sound_note(on, note, vel, g.part, 0);
}

static int key_note(unsigned key) {
    return 53 + (int)key + 12 * g.octave;
}

static void random_patch(void) {
    int i = rmplr_select_patch(g.pool, g.pool_n, cat_now(), NULL, 0, rmplr_rng_next(&g.rng));
    if (i >= 0) {
        focus(i);
        app_say("PATCH", g.bank.patches[i].name);
    } else {
        app_say("PATCH", "NONE");
    }
}

static void make_set(void) {
    int locked[RMPLR_SET_ROLES];
    int role;
    RmplrSet next;
    char err[64];
    for (role = 0; role < RMPLR_SET_ROLES; role++)
        locked[role] = g.has_set ? g.set.locked[role] : -1;
    if (rmplr_generate_set(g.pool, g.pool_n, locked, NULL, rmplr_rng_next(&g.rng), &next, err, (int)sizeof err) != 0) {
        app_say("SET", "NONE");
        return;
    }
    g.set = next;
    g.has_set = 1;
    g.view = 0;
    for (role = 0; role < RMPLR_SET_ROLES; role++) {
        if (g.set.part[role] >= 0) {
            g.part_patch[role] = g.set.part[role];
            rmplr_sampler_set_part(&g.sampler, role, g.set.part[role]);
        }
    }
    if (g.part >= 0 && g.part < RMPLR_SET_ROLES && g.set.part[g.part] >= 0)
        focus(g.set.part[g.part]);
    app_say("SET", g.set.family);
}

static void toggle_lock(void) {
    if (!g.has_set || g.part < 0 || g.part >= RMPLR_SET_ROLES) {
        app_say("LOCK", "NO SET");
        return;
    }
    if (g.set.locked[g.part] >= 0) {
        g.set.locked[g.part] = -1;
        app_say("UNLOCK", PARTS[g.part]);
    } else {
        g.set.locked[g.part] = g.patch;
        app_say("LOCK", PARTS[g.part]);
    }
    g.redraw = 1;
}

static void select_part(int part) {
    if (part < 0) part = 0;
    g.part = part % RMPLR_SET_ROLES;
    if (g.part_patch[g.part] < 0 && g.patch >= 0) {
        g.part_patch[g.part] = g.patch;
        rmplr_sampler_set_part(&g.sampler, g.part, g.patch);
        g.redraw = 1;
    } else if (g.part_patch[g.part] >= 0) {
        focus(g.part_patch[g.part]);
    } else {
        g.redraw = 1;
    }
    app_say("PART", PARTS[g.part]);
}

static void midi_in(void) {
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xF0u;
        uint32_t d1 = (pkt >> 16) & 0x7Fu;
        uint32_t d2 = pkt >> 24;
        (void)port;
        if (st == 0x90u && d2) note_event(1, (int)d1, (int)d2);
        else if (st == 0x80u || st == 0x90u) note_event(0, (int)d1, 0);
    }
}

static void keys_in(void) {
    uint32_t now = plat_keys();
    uint32_t changed = now ^ g.keys;
    unsigned k;
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if (!(changed & bit)) continue;
        if (now & bit) note_event(1, key_note(k), 100);
        else note_event(0, key_note(k), 0);
    }
    if (changed) g.redraw = 1;
    g.keys = now;
}

static int rise(uint32_t now, unsigned button) {
    uint32_t bit = 1u << button;
    return (now & bit) && !(g.btn & bit);
}

static void stop_arp(void) {
    RmplrTrig tr;
    int n = rmplr_arp_stop(&g.arp, g.part, &tr, 1);
    /* Same path as a generated arp note, so transpose and the loop see the off. */
    if (n) sound_note(tr.on, tr.note, tr.vel, tr.part, 1);
}

static void start_play(void) {
    g.seq.playing = 1;
    g.seq.active_step = -1;
    g.seq.next_clock = g.clock;
    g.seq.held_mask = 0;
    g.seq.playhead = 0;
    g.seq.loop_seen = g.clock;
    g.seq.loop_origin = g.clock;
    g.seq.loop_kick = 1;
}

static void stop_play(void) {
    RmplrTrig tr[16];
    int n = rmplr_seq_release(&g.seq, tr, RMPLR_SEQ_TRACKS);
    int i;
    g.seq.playing = 0;
    g.seq.recording = 0;
    rmplr_rec_stop(&g.rec);
    for (i = 0; i < n; i++)
        sound_note(tr[i].on, tr[i].note, tr[i].vel, tr[i].part, 2);
    n = rmplr_seq_loop_release(&g.seq, tr, 16);
    for (i = 0; i < n; i++)
        rmplr_sampler_note(&g.sampler, tr[i].on, tr[i].note, tr[i].vel, tr[i].part);
}

static uint8_t store_blob[3840];

static void save_performance(void) {
    int n = rmplr_seq_export(&g.seq, g.part_patch, store_blob, (int)sizeof store_blob);
    if (n < 0 || plat_store_save(OBJ_SETTINGS, store_blob, (uint32_t)n) != 0)
        app_say("SAVE", "FAIL");
    else
        app_say("SAVE", "OK");
}

static void load_performance(void) {
    int n = plat_store_load(OBJ_SETTINGS, store_blob, (uint32_t)sizeof store_blob);
    int part;
    if (n <= 0) return;
    if (rmplr_seq_import(&g.seq, g.part_patch, store_blob, n) != 0) return;
    for (part = 0; part < RMPLR_PARTS; part++) {
        if (g.part_patch[part] >= 0)
            rmplr_sampler_set_part(&g.sampler, part, g.part_patch[part]);
    }
}

static void buttons_in(void) {
    uint32_t now = plat_buttons();
    int e;
    int b;
    for (b = 0; b < RMPLR_PARTS; b++) {
        if (!rise(now, (unsigned)(B_FX + b))) continue;
        if (now & (1u << B_EDIT)) {
            g.part = b;
            if (g.part_patch[b] >= 0) g.patch = g.part_patch[b];
            toggle_lock();
        } else {
            select_part(b);
        }
    }
    if (rise(now, B_HOME)) {
        stop_arp();
        if (g.view == 0)
            g.home_detail = !g.home_detail;
        else {
            g.view = 0;
            g.home_detail = 0;
        }
        app_say(g.home_detail ? "PATCH" : "LIBRARY", "");
    }
    if (rise(now, B_ARP)) {
        g.view = 1;
        g.part = g.part & 3;
        g.arp.on = 1;
        g.arp.enabled[g.part] = 1;
        g.arp.focus = g.part;
        g.arp.next_clock[g.part] = g.clock;
        if (!g.seq.playing) {
            g.seq.active_step = -1;
            g.seq.next_clock = g.clock;
        }
        app_say("ARP", rmplr_arp_pattern_name(g.arp.pattern[g.part]));
    }
    if (rise(now, B_SEQ)) {
        stop_arp();
        g.view = 2;
        app_say("SEQ", g.seq.playing ? "PLAY" : "STOP");
    }
    if (rise(now, B_PLAY)) {
        if (g.seq.playing) {
            stop_play();
            app_say("PLAY", "STOP");
        } else {
            start_play();
            app_say("PLAY", "RUN");
        }
        g.redraw = 1;
    }
    if (rise(now, B_REC)) {
        int again = g.seq.loop_locked;
        stop_arp();
        g.view = 3;
        if (g.seq.recording) {
            g.seq.recording = 0;
            rmplr_rec_stop(&g.rec);
            app_say("REC", "STOP");
        } else {
            if (!g.seq.playing) start_play();
            rmplr_seq_loop_begin(&g.seq, g.part, 44100u, g.clock);
            rmplr_rec_arm(&g.rec, again ? 1 : 0);
            g.seq.recording = 1;
            app_say("REC", "ARMED");
        }
        g.redraw = 1;
    }
    if (rise(now, B_GLO)) {
        if (g.view == 3) {
            if (rmplr_seq_loop_clear(&g.seq, g.part) > 0)
                app_say("CLEAR", "DONE");
            else
                app_say("CLEAR", "AGAIN");
        } else {
            g.fx.mode = (g.fx.mode + 1) & 3;
            rmplr_sampler_set_fx(&g.sampler, g.fx.mode);
            app_say("FX", rmplr_fx_name(g.fx.mode));
        }
    }
    if (rise(now, B_EDIT) &&
        !(now & ((1u << B_FX) | (1u << B_SEL) | (1u << B_ENV) | (1u << B_LFO)))) {
        if (g.view == 3) {
            rmplr_seq_loop_undo(&g.seq, g.part);
            app_say("UNDO", "");
        } else {
            random_patch();
        }
    }
    if (rise(now, B_SAVE)) save_performance();
    if (rise(now, B_OCTUP)) {
        g.octave = clamp(g.octave + 1, -3, 4);
        app_say("OCT", "");
    }
    if (rise(now, B_OCTDN)) {
        g.octave = clamp(g.octave - 1, -3, 4);
        app_say("OCT", "");
    }
    e = plat_enc(EN_K1) + plat_enc(EN_SELECT);
    if (e && g.bank.count > 0) {
        int n = g.bank.count;
        int i = g.patch;
        if (i < 0) i = 0;
        i = (i + e) % n;
        if (i < 0) i += n;
        focus(i);
    }
    e = plat_enc(EN_K2) + plat_enc(EN_ALGO);
    if (e && g.view == 3) {
        static const int bars[5] = {1, 2, 4, 8, 16};
        char nb[8];
        int i, at = 2;
        for (i = 0; i < 5; i++) if (bars[i] == g.seq.loop_bars) at = i;
        at += e > 0 ? 1 : -1;
        if (at < 0) at = 0;
        if (at > 4) at = 4;
        if (rmplr_seq_set_bars(&g.seq, bars[at]) == 0) {
            put_u(nb, (int)sizeof nb, (unsigned)g.seq.loop_bars);
            app_say("BARS", nb);
        } else {
            app_say("BARS", "LOCK");
        }
    } else if (e && g.ncats > 0) {
        int n = g.ncats + 1;
        int i = g.cat_i + 1 + e;
        while (i < 0) i += n;
        i %= n;
        g.cat_i = i - 1;
        app_say("CAT", g.cat_i < 0 ? "ALL" : g.cats[g.cat_i]);
    }
    e = plat_enc(EN_K3) + plat_enc(EN_PRESET);
    if (e) select_part(g.part + e);
    e = plat_enc(EN_K4);
    if (e) {
        g.octave = clamp(g.octave + e, -3, 4);
        app_say("OCT", "");
    }
    g.btn = now;
}

static void input(void) {
    if (g.silent) return;
    midi_in();
    keys_in();
    buttons_in();
}

static void line(int32_t x, int32_t y, const char *a, const char *b) {
    int32_t nx = cv_text(x, y, &FONT_XS, a, C_GRAY);
    cv_text(nx + 8, y, &FONT_XS, b ? b : "", C_HI);
}

static void draw(void) {
    char t[24];
    const RmplrPatchRec *p = NULL;
    uint32_t now = plat_ms();
    int show = now < g.msg_until;
    if (g.patch >= 0 && g.patch < g.bank.count) p = &g.bank.patches[g.patch];
    cv_begin(240, 36, C_BLACK);
    if (show) {
        int32_t x = cv_text(8, 8, &FONT_B, g.msg0, C_WHITE);
        cv_text(x + 8, 12, &FONT_XS, g.msg1, C_HI);
    } else {
        int32_t x = cv_text(8, 8, &FONT_B, "RMPLR", C_WHITE);
        cv_text(x + 10, 12, &FONT_XS, VIEWS[g.view & 3], C_HI);
        if (p) cv_text(8, 24, &FONT_XS, p->name, C_WHITE);
    }
    cv_blit(0, 0);

    cv_begin(240, 148, C_BLACK);
    if (g.view == 0) {
        int role;
        line(8, 4, g.home_detail ? "PATCH" : "LIB", cat_now() ? cat_now() : "ALL");
        for (role = 0; role < 4; role++) {
            const char *name = "-";
            int idx = g.part_patch[role];
            if (idx >= 0 && idx < g.bank.count) name = g.bank.patches[idx].name;
            line(8, 22 + role * 16, PARTS[role], name);
            if (g.has_set && g.set.locked[role] >= 0)
                cv_text(200, 22 + role * 16, &FONT_XS, "L", C_WHITE);
            if (role == g.part)
                cv_text(188, 22 + role * 16, &FONT_XS, ">", C_HI);
        }
        line(8, 92, "FX", rmplr_fx_name(g.fx.mode));
    } else if (g.view == 1) {
        line(8, 8, "ARP", g.arp.enabled[g.part & 3] ? "ON" : "OFF");
        line(8, 24, "ORDER", rmplr_arp_pattern_name(g.arp.pattern[g.part & 3]));
        put_u(t, (int)sizeof t, (unsigned)rmplr_arp_held(&g.arp));
        line(8, 40, "HELD", t);
        line(8, 56, "PART", PARTS[g.part & 3]);
        line(8, 72, "PLAY", g.seq.playing ? "RUN" : "STOP");
    } else if (g.view == 2) {
        int s;
        char grid[RMPLR_SEQ_STEPS + 1];
        int part = g.part & 3;
        for (s = 0; s < RMPLR_SEQ_STEPS; s++)
            grid[s] = g.seq.step[part][s].on ? '*' : '.';
        grid[RMPLR_SEQ_STEPS] = 0;
        line(8, 8, "PLAY", g.seq.playing ? "RUN" : "STOP");
        put_u(t, (int)sizeof t, (unsigned)g.seq.bpm);
        line(8, 24, "BPM", t);
        line(8, 40, "STEPS", grid);
        line(8, 56, "PART", PARTS[part]);
        line(8, 72, "REC", g.seq.recording ? "ARMED" : "STOP");
    } else {
        line(8, 8, "TAKE", g.seq.recording ? "ARMED" : "STOP");
        put_u(t, (int)sizeof t, (unsigned)(g.seq.loop_bars > 0 ? g.seq.loop_bars : 4));
        line(8, 24, "LOOP", t);
        put_u(t, (int)sizeof t, g.rec.take_count);
        line(8, 40, "EVENTS", t);
        put_u(t, (int)sizeof t, g.rec.dropped_take);
        line(8, 56, "DROPPED", t);
        line(8, 72, "PLAY", g.seq.playing ? "RUN" : "STOP");
    }
    cv_blit(0, 40);

    cv_begin(240, 36, C_BLACK);
    put_i(t, (int)sizeof t, g.octave);
    line(8, 8, "OCT", t);
    line(80, 8, "PART", PARTS[g.part & 3]);
    line(170, 8, "REC", g.seq.recording ? "ON" : "OFF");
    cv_blit(0, 196);
}

void app_say(const char *a, const char *b) {
    copy_cap(g.msg0, (int)sizeof g.msg0, a ? a : "");
    copy_cap(g.msg1, (int)sizeof g.msg1, b ? b : "");
    g.msg_until = plat_ms() + 900u;
    g.redraw = 1;
    if (ann_on()) ann_say(g.msg0, g.msg1[0] ? g.msg1 : 0, ANN_NOW);
}

void app_init(void) {
    size_t n = (size_t)(rmplr_bank_blob_end - rmplr_bank_blob);
    int i;
    int guitar;
    memset(&g, 0, sizeof g);
    g.patch = -1;
    g.cat_i = -1;
    g.octave = 0;
    g.rng = 1u;
    for (i = 0; i < RMPLR_SET_ROLES; i++) {
        g.set.part[i] = -1;
        g.set.locked[i] = -1;
    }
    rmplr_sampler_init(&g.sampler);
    rmplr_rec_init(&g.rec);
    rmplr_seq_init(&g.seq);
    rmplr_arp_init(&g.arp);
    rmplr_fx_init(&g.fx);
    for (i = 0; i < RMPLR_PARTS; i++) g.part_patch[i] = -1;
    if (rmplr_bank_use(&g.bank, rmplr_bank_blob, n) != 0) {
        copy_cap(g.msg0, (int)sizeof g.msg0, "BANK");
        copy_cap(g.msg1, (int)sizeof g.msg1, "BAD");
        return;
    }
    fill_pool();
    guitar = rmplr_bank_find(&g.bank, "acoustic_note_guitar_almostthere");
    focus(guitar >= 0 ? guitar : 0);
    load_performance();
}

void app_panic(void) {
    int i;
    g.silent = 1;
    for (i = 0; i < RMPLR_VOICES; i++) rmplr_voice_clear(&g.sampler.voices[i]);
}

void app_ui_init(void) {
    lcd_fill(0, 0, 240, 240, C_BLACK);
    g.redraw = 1;
    g.msg_until = plat_ms() + 900u;
}

void app_input_only(void) { input(); }

static void perform(void) {
    int guard = 0;
    int running;
    RmplrTrig tr[8];
    int n;
    int i;
    if (g.silent) return;
    running = g.seq.playing || g.arp.on;
    while (running && rmplr_seq_due(&g.seq, 1, g.clock, 44100u) && guard++ < 8) {
        if (g.seq.playing) {
            n = rmplr_seq_fire(&g.seq, tr, 8);
            for (i = 0; i < n; i++)
                sound_note(tr[i].on, tr[i].note, tr[i].vel, tr[i].part, 2);
        }
    }
    if (g.arp.enabled[0] || g.arp.enabled[1] || g.arp.enabled[2] || g.arp.enabled[3]) {
        n = rmplr_arp_poll(&g.arp, g.clock, 44100u, g.seq.bpm, tr, 8);
        for (i = 0; i < n; i++)
            sound_note(tr[i].on, tr[i].note, tr[i].vel, tr[i].part, 1);
    }
    if (g.seq.playing) {
        n = rmplr_seq_loop_poll(&g.seq, g.clock, tr, 8);
        for (i = 0; i < n; i++)
            rmplr_sampler_note(&g.sampler, tr[i].on, tr[i].note, tr[i].vel, tr[i].part);
    }
    n = rmplr_fx_poll(&g.fx, g.clock, tr, 8);
    for (i = 0; i < n; i++)
        sound_note(tr[i].on, tr[i].note, tr[i].vel, tr[i].part, 3);
}

void app_frame(void) {
    uint32_t leds = 0;
    input();
    perform();
    leds |= 1u << (unsigned)(B_FX + (g.part & 3));
    if (g.view == 0) leds |= 1u << B_HOME;
    else if (g.view == 1) leds |= 1u << B_ARP;
    else if (g.view == 2) leds |= 1u << B_SEQ;
    else leds |= 1u << B_REC;
    if (g.seq.playing) leds |= 1u << B_PLAY;
    if (g.seq.recording) leds |= 1u << B_REC;
    if (g.fx.mode) leds |= 1u << B_GLO;
    if (g.msg_until && plat_ms() >= g.msg_until) {
        g.msg_until = 0;
        g.redraw = 1;
    }
    plat_leds(leds, g.keys);
    if (g.redraw) {
        g.redraw = 0;
        draw();
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12) {
    static int16_t mono[64];
    uint32_t done = 0;
    if (g.silent || !lr) {
        uint32_t i;
        for (i = 0; lr && i < n * 2u; i++) lr[i] = 0;
        return;
    }
    while (done < n) {
        uint32_t k = n - done;
        uint32_t i;
        if (k > 64u) k = 64u;
        rmplr_sampler_render(&g.sampler, mono, k, 44100u);
        for (i = 0; i < k; i++) {
            int32_t s = rmplr_apply_master(mono[i], master_q12);
            lr[2u * (done + i)] = s;
            lr[2u * (done + i) + 1] = s;
        }
        done += k;
    }
    g.clock += n;
}
