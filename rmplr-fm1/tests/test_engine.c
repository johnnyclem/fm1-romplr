#include "../firmware/performance/dispatch.h"
#include "../firmware/engine/envelope.h"
#include "../firmware/engine/sample_cache.h"
#include "../firmware/library/categories.h"
#include "../firmware/library/sets.h"
#include "../firmware/performance/keyboard.h"
#include "../firmware/platform/fm1_glue.h"
#include "../firmware/ui/model.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
static int passes;

#define EXPECT(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        fails++; \
    } else passes++; \
} while (0)

static int16_t k_pcm[8] = {8000, 8000, 8000, 8000, 8000, 8000, 8000, 8000};

static void fill_patch(RmplrPatchRec *patch, const char *id, const char *name) {
    memset(patch, 0, sizeof *patch);
    snprintf(patch->id, sizeof patch->id, "%s", id);
    snprintf(patch->name, sizeof patch->name, "%s", name);
    patch->oneshot = 1;
    patch->zone_count = 1;
    patch->level_q15 = 32767;
    patch->sustain_q15 = 32767;
    patch->zones[0].root = 60;
    patch->zones[0].low = 0;
    patch->zones[0].high = 127;
    patch->zones[0].gain_q15 = 32767;
    patch->zones[0].pcm_offset = 0;
    patch->zones[0].pcm_frames = 8;
}

static RmplrApp *new_app(void) {
    RmplrApp *app = calloc(1, sizeof *app);
    EXPECT(app != NULL);
    if (!app) exit(1);
    rmplr_app_init(app);
    return app;
}

static void bind_synth(RmplrApp *app) {
    app->bank.sample_rate = 22050;
    app->bank.count = 1;
    app->bank.pcm = k_pcm;
    app->bank.pcm_frames = 8;
    fill_patch(&app->bank.patches[0], "acoustic_note_guitar_almostthere", "Guitar AlmostThere");
    rmplr_app_reindex(app);
    EXPECT(rmplr_app_focus_id(app, "acoustic_note_guitar_almostthere") == 0);
}

static int peak_of(const int16_t *buf, unsigned n) {
    int peak = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        int v = buf[i] < 0 ? -buf[i] : buf[i];
        if (v > peak) peak = v;
    }
    return peak;
}

static void test_pitch_and_envelope(void) {
    int dead = 0;
    EXPECT(rmplr_speed_q16(60, 60, 22050, 22050) == 65536);
    EXPECT(rmplr_speed_q16(72, 60, 22050, 22050) == 131072);
    EXPECT(rmplr_speed_q16(48, 60, 22050, 22050) == 32768);
    EXPECT(rmplr_speed_q16(60, 60, 22050, 44100) == 32768);
    EXPECT(rmplr_envelope(0, 10, 0, 32767, UINT32_MAX, 0, 1, &dead) == 0);
    EXPECT(rmplr_envelope(5, 10, 0, 32767, UINT32_MAX, 0, 1, &dead) == (int16_t)(5 * 32767 / 10));
    EXPECT(dead == 0);
    EXPECT(rmplr_envelope(0, 0, 0, 32767, 0, 0, 0, &dead) == 0);
    EXPECT(dead == 1);
}

static void test_layout(void) {
    EXPECT(sizeof(RmplrZoneRec) == 16);
    EXPECT(sizeof(RmplrPatchRec) == 232);
    EXPECT(offsetof(RmplrPatchRec, role) == 152);
    EXPECT(offsetof(RmplrPatchRec, level_q15) == 156);
    EXPECT(offsetof(RmplrPatchRec, zones) == 168);
}

static void test_catalog(void) {
    char family[32];
    EXPECT(rmplr_role_of("acoustic_note_guitar_almostthere") == RMPLR_ROLE_LEAD);
    rmplr_family_of("acoustic_note_guitar_almostthere", family, (int)sizeof family);
    EXPECT(strcmp(family, "almostthere") == 0);
    EXPECT(rmplr_role_of("synth_note_bass_almostthere") == RMPLR_ROLE_BASS);
    EXPECT(rmplr_role_of("chord_chord_almostthere_1") == RMPLR_ROLE_CHORD);
    EXPECT(rmplr_role_of("vocal_vox_almostthere") == RMPLR_ROLE_NONE);
    EXPECT(rmplr_key_note(0, 0) == 48);
    EXPECT(rmplr_key_note(26, 0) == 74);
    EXPECT(rmplr_key_note(26, 8) < 0);
}

static void test_set_lock_and_empty_role(void) {
    RmplrPoolItem pool[3];
    int locked[4] = {-1, -1, -1, -1};
    RmplrSet set;
    char err[64];
    memset(pool, 0, sizeof pool);
    pool[0].id = "synth_note_synth_cloud";
    pool[0].role = RMPLR_ROLE_SYNTH;
    pool[0].local_index = 0;
    pool[1].id = "synth_note_bass_cloud";
    pool[1].role = RMPLR_ROLE_BASS;
    pool[1].local_index = 1;
    pool[2].id = "synth_note_bass_cloud_2";
    pool[2].role = RMPLR_ROLE_BASS;
    pool[2].local_index = 2;
    EXPECT(rmplr_generate_set(pool, 3, locked, "cloud", 0, &set, err, (int)sizeof err) == 0);
    EXPECT(strcmp(set.family, "cloud") == 0);
    EXPECT(set.part[0] == 0);
    EXPECT(set.part[1] == 2); /* pick 0, bass offset 17, 17 % 2 == 1 -> pool index 2 */
    EXPECT(set.part[2] == -1);
    EXPECT(set.part[3] == -1);
    EXPECT(set.harmonic_verified == 0);
    locked[1] = 1;
    EXPECT(rmplr_generate_set(pool, 3, locked, "cloud", 0, &set, err, (int)sizeof err) == 0);
    EXPECT(set.part[1] == 1);
    locked[1] = 0;
    EXPECT(rmplr_generate_set(pool, 3, locked, "cloud", 0, &set, err, (int)sizeof err) != 0);
}

static void test_audio_ignores_recorder(void) {
    RmplrApp *app = new_app();
    int16_t block[64];
    int16_t stereo[64];
    uint16_t before;
    int i;
    bind_synth(app);
    rmplr_rec_arm(&app->rec, 0);
    for (i = 0; i < RMPLR_REC_CAP; i++)
        rmplr_rec_log(&app->rec, (uint32_t)i, RMPLR_EV_ON, 60, 100, 0, 0);
    EXPECT(app->rec.take_count == RMPLR_REC_CAP);
    before = app->rec.take_count;
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    EXPECT(app->rec.take_count == before);
    EXPECT(app->rec.dropped_take >= 1);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(peak_of(block, 64) > 1000);
    EXPECT(app->rec.take_count == before);
    app->sampler.in_audio = 1;
    EXPECT(rmplr_sampler_commit(&app->sampler, &app->bank, 0) != 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 60, 0) != 0);
    app->sampler.in_audio = 0;
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    rmplr_fm1_fill_block(app, stereo, 32, 22050);
    EXPECT(stereo[0] == stereo[1]);
    EXPECT(peak_of(stereo, 64) > 1000);
    rmplr_app_free(app);
    free(app);
}

static void test_extended_host_patch_is_silent(void) {
    RmplrApp *app = new_app();
    int16_t block[32];
    const char *path = "/tmp/rmplr-fm1-host-ids.txt";
    FILE *f = fopen(path, "w");
    uint16_t ring;
    EXPECT(f != NULL);
    fputs("bass_only_on_the_host\n", f);
    fclose(f);
    bind_synth(app);
    EXPECT(rmplr_app_load_host_ids(app, path) == 0);
    EXPECT(rmplr_app_focus_id(app, "bass_only_on_the_host") < 0);
    EXPECT(rmplr_ui_control(app, UI_MODE, 1, 0) == 0);
    EXPECT(rmplr_app_focus_id(app, "bass_only_on_the_host") >= 0);
    ring = app->rec.ring_count;
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    EXPECT(app->rec.ring_count == (uint16_t)(ring + 1));
    rmplr_app_render(app, block, 32, 22050);
    EXPECT(peak_of(block, 32) == 0);
    EXPECT(app->host_program[0] != 0);
    rmplr_app_free(app);
    free(app);
}

static int active_notes(const RmplrApp *app, int note) {
    int n = 0;
    int i;
    for (i = 0; i < RMPLR_VOICES; i++) {
        if (app->sampler.voices[i].active && app->sampler.voices[i].note == (uint8_t)note)
            n++;
    }
    return n;
}

static void test_screens_and_sequence(void) {
    RmplrApp *app = new_app();
    char screen[1024];
    int16_t block[128];
    bind_synth(app);
    app->bank.count = 2;
    fill_patch(&app->bank.patches[1], "synth_note_bass_almostthere", "Bass AlmostThere");
    rmplr_app_reindex(app);
    EXPECT(rmplr_ui_control(app, UI_HOME, 0, 0) == 0);
    EXPECT(rmplr_ui_text(app, screen, (int)sizeof screen) > 0);
    EXPECT(strstr(screen, "RmPLR / HOME") != NULL);
    EXPECT(strstr(screen, "SYNTH") != NULL);
    EXPECT(strstr(screen, "STANDALONE") != NULL);
    EXPECT(rmplr_ui_control(app, UI_ARP, 0, 0) == 0);
    rmplr_ui_text(app, screen, (int)sizeof screen);
    EXPECT(strstr(screen, "ARP") != NULL);
    EXPECT(rmplr_ui_control(app, UI_SEQ_PAGE, 0, 0) == 0);
    rmplr_ui_text(app, screen, (int)sizeof screen);
    EXPECT(strstr(screen, "SEQ") != NULL);
    EXPECT(rmplr_ui_control(app, UI_HOME, 0, 0) == 0);
    EXPECT(rmplr_app_focus_id(app, "acoustic_note_guitar_almostthere") == 0);
    app->seq.step[0][0].on = 1;
    app->seq.step[0][0].note = 60;
    app->seq.step[0][0].vel = 110;
    app->part = 0;
    memset(block, 0, sizeof block);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(peak_of(block, 64) == 0);
    EXPECT(rmplr_ui_control(app, UI_SEQ_TOGGLE, 0, 0) == 0);
    rmplr_seq_poll(app);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(peak_of(block, 64) > 1000);
    EXPECT(rmplr_rec_retrospective(&app->rec) > 0);
    EXPECT(rmplr_rec_write_smf(&app->rec, "/tmp/rmplr-fm1-test.mid", 120, 0) == 0);
    {
        FILE *mid = fopen("/tmp/rmplr-fm1-test.mid", "rb");
        char mag[4];
        EXPECT(mid != NULL);
        EXPECT(fread(mag, 1, 4, mid) == 4);
        EXPECT(memcmp(mag, "MThd", 4) == 0);
        fclose(mid);
    }
    rmplr_app_free(app);
    free(app);
}

static int count_below(const int16_t *buf, unsigned n, int limit) {
    int c = 0;
    unsigned i;
    for (i = 0; i < n; i++) if (buf[i] > -limit && buf[i] < limit) c++;
    return c;
}

static void test_loop_and_release(void) {
    RmplrApp *app = new_app();
    int16_t block[64];
    int16_t tail[32];
    int16_t body[32];
    RmplrLoopRec *loop;
    int i;
    bind_synth(app);
    for (i = 0; i < 32; i++) body[i] = 8000;
    body[0] = 0;
    body[1] = 0;
    app->bank.pcm = body;
    app->bank.pcm_frames = 32;
    app->bank.patches[0].zones[0].pcm_frames = 32;
    EXPECT(app->bank.patches[0].oneshot == 1);
    EXPECT(rmplr_zone_play(&app->bank.patches[0], NULL) == RMPLR_PLAY_LOOP);
    loop = &app->bank.loops[0][0];
    loop->start = 4;
    loop->end = 32;
    loop->mode = RMPLR_LOOP_AUTO;
    EXPECT(rmplr_zone_play(&app->bank.patches[0], loop) == RMPLR_PLAY_LOOP);
    EXPECT(rmplr_loop_points_ok(loop, 32) == 1);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    memset(block, 0, sizeof block);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(peak_of(block, 8) > 1000);
    EXPECT(peak_of(block + 32, 32) > 1000);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 60, 0) == 0);
    memset(tail, 0, sizeof tail);
    rmplr_app_render(app, tail, 8, 22050);
    EXPECT(peak_of(tail, 8) == 0);

    loop->flags = RMPLR_LF_WEAK;
    loop->start = 0;
    loop->end = 0;
    EXPECT(rmplr_loop_points_ok(loop, 32) == 0);
    EXPECT(rmplr_zone_play(&app->bank.patches[0], loop) == RMPLR_PLAY_LOOP);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    memset(block, 0, sizeof block);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(peak_of(block + 32, 32) > 1000);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 60, 0) == 0);
    memset(tail, 0x7f, sizeof tail);
    rmplr_app_render(app, tail, 8, 22050);
    EXPECT(peak_of(tail, 8) == 0);

    loop->flags = 0;
    loop->start = 4;
    loop->end = 32;
    loop->mode = RMPLR_LOOP_FORCE_SHOT;
    EXPECT(rmplr_zone_play(&app->bank.patches[0], loop) == RMPLR_PLAY_ONESHOT);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 61, 100) == 0);
    memset(block, 0, sizeof block);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(peak_of(block, 8) > 1000);
    EXPECT(peak_of(block + 32, 32) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 61, 100) == 0);
    rmplr_app_render(app, block, 4, 22050);
    EXPECT(peak_of(block, 4) > 1000);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 61, 0) == 0);
    rmplr_app_render(app, tail, 8, 22050);
    EXPECT(peak_of(tail, 8) > 1000);

    app->bank.patches[0].oneshot = 0;
    loop->mode = RMPLR_LOOP_FORCE_GATE;
    EXPECT(rmplr_zone_play(&app->bank.patches[0], loop) == RMPLR_PLAY_GATED);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 62, 100) == 0);
    memset(block, 0, sizeof block);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(peak_of(block, 8) > 1000);
    EXPECT(peak_of(block + 32, 32) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 62, 100) == 0);
    rmplr_app_render(app, block, 4, 22050);
    EXPECT(peak_of(block, 4) > 1000);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 62, 0) == 0);
    memset(tail, 0, sizeof tail);
    rmplr_app_render(app, tail, 16, 22050);
    EXPECT(peak_of(tail, 16) == 0);

    app->bank.patches[0].oneshot = 1;
    loop->mode = RMPLR_LOOP_FORCE_LOOP;
    loop->xfade = 0;
    EXPECT(rmplr_zone_play(&app->bank.patches[0], loop) == RMPLR_PLAY_LOOP);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 64, 110) == 0);
    memset(block, 0, sizeof block);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(peak_of(block + 32, 32) > 1000);
    EXPECT(count_below(block, 64, 100) <= 2);
    EXPECT(count_below(block, 8, 100) >= 1);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 64, 0) == 0);
    memset(tail, 0, sizeof tail);
    rmplr_app_render(app, tail, 16, 22050);
    EXPECT(peak_of(tail, 16) == 0);
    rmplr_app_free(app);
    free(app);
}

static void test_quiet_tail_loop_stays_loud(void) {
    RmplrApp *app = new_app();
    int16_t pcm[256];
    int16_t block[512];
    int i;
    bind_synth(app);
    for (i = 0; i < 160; i++) pcm[i] = (i & 8) ? 12000 : -12000;
    for (; i < 256; i++) pcm[i] = 0;
    app->bank.pcm = pcm;
    app->bank.pcm_frames = 256;
    app->bank.patches[0].zones[0].pcm_frames = 256;
    app->bank.loops[0][0].start = 200;
    app->bank.loops[0][0].end = 248;
    app->bank.loops[0][0].xfade = 4;
    app->bank.loops[0][0].mode = RMPLR_LOOP_FORCE_LOOP;
    app->bank.loops[0][0].flags = RMPLR_LF_PROPOSED;
    EXPECT(rmplr_loop_points_ok(&app->bank.loops[0][0], 256) == 1);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 110) == 0);
    memset(block, 0, sizeof block);
    rmplr_app_render(app, block, 512, 22050);
    EXPECT(peak_of(block, 64) > 4000);
    EXPECT(peak_of(block + 256, 256) > 4000);
    rmplr_app_free(app);
    free(app);
}

/* A missing loop must hold the body. Wrapping the whole zone brings the
 * attack back and is the staccato a held key was making. */
static void test_body_loop_skips_the_attack(void) {
    RmplrApp *app = new_app();
    static int16_t clip[128];
    int16_t later[256];
    unsigned i;
    bind_synth(app);
    clip[0] = 30000;
    for (i = 1; i < 128; i++) clip[i] = 4000;
    app->bank.pcm = clip;
    app->bank.pcm_frames = 128;
    app->bank.patches[0].zones[0].pcm_frames = 128;
    app->bank.loops[0][0].start = 0;
    app->bank.loops[0][0].end = 0;
    app->bank.loops[0][0].flags = RMPLR_LF_WEAK;
    EXPECT(rmplr_loop_points_ok(&app->bank.loops[0][0], 128) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 110) == 0);
    rmplr_app_render(app, later, 64, 22050);
    memset(later, 0, sizeof later);
    rmplr_app_render(app, later, 256, 22050);
    EXPECT(peak_of(later, 256) > 1000);
    EXPECT(peak_of(later, 256) < 10000);
    rmplr_app_free(app);
    free(app);
}

static void test_four_part_loop(void) {
    RmplrApp *app = new_app();
    int16_t block[64];
    bind_synth(app);
    EXPECT(rmplr_ui_control(app, UI_PART, 1, 0) == 0);
    EXPECT(app->part == 1);
    EXPECT(app->part_patch[1] == 0);
    EXPECT(rmplr_ui_control(app, UI_REC, 0, 0) == 0);
    EXPECT(app->seq.recording == 1);
    EXPECT(app->seq.playing == 1);
    EXPECT(app->view == RMPLR_VIEW_REC);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 67, 100) == 0);
    EXPECT(app->seq.step[1][0].on == 1);
    EXPECT(app->seq.step[1][0].note == 67);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 67, 90) == 0);
    EXPECT(app->seq.step[1][0].on == 0);
    app->seq.step[0][0].on = 1;
    app->seq.step[0][0].note = 60;
    app->seq.step[0][0].vel = 110;
    app->seq.step[1][0].on = 1;
    app->seq.step[1][0].note = 64;
    app->seq.step[1][0].vel = 100;
    /* The MIDI take owns a track. This check is the step grid, so empty it. */
    app->seq.loop_track[0].count = 0;
    app->seq.loop_track[1].count = 0;
    app->seq.active_step = -1;
    app->seq.next_clock = app->clock;
    rmplr_seq_poll(app);
    memset(block, 0, sizeof block);
    rmplr_app_render(app, block, 4, 22050);
    EXPECT(active_notes(app, 60) >= 1);
    EXPECT(active_notes(app, 64) >= 1);
    EXPECT(peak_of(block, 4) > 1000);
    rmplr_app_free(app);
    free(app);
}

static void test_arp_walk(void) {
    RmplrApp *app = new_app();
    int16_t block[32];
    unsigned step;
    bind_synth(app);
    app->bank.patches[0].oneshot = 0;
    EXPECT(rmplr_ui_control(app, UI_ARP, 0, 0) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 67, 100) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 64, 100) == 0);
    EXPECT(active_notes(app, 60) == 0);
    rmplr_seq_poll(app);
    rmplr_app_render(app, block, 4, 22050);
    EXPECT(active_notes(app, 60) == 1);
    step = rmplr_seq_step_samples(&app->seq, 22050);
    app->clock += step;
    rmplr_seq_poll(app);
    rmplr_app_render(app, block, 4, 22050);
    EXPECT(active_notes(app, 64) == 1);
    EXPECT(active_notes(app, 60) == 0);
    EXPECT(rmplr_ui_control(app, UI_HOME, 0, 0) == 0);
    EXPECT(app->arp.on == 0);
    rmplr_app_free(app);
    free(app);
}

static void test_fx_echo_and_delay(void) {
    RmplrApp *app = new_app();
    int16_t *block;
    uint16_t ring;
    unsigned step;
    bind_synth(app);
    EXPECT(rmplr_ui_control(app, UI_FX, 0, 0) == 0);
    EXPECT(app->fx.mode == RMPLR_FX_ECHO);
    EXPECT(strcmp(rmplr_fx_name(app->fx.mode), "ECHO") == 0);
    ring = app->rec.ring_count;
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    step = rmplr_seq_step_samples(&app->seq, 22050);
    app->clock += step + 1;
    rmplr_seq_poll(app);
    EXPECT(app->rec.ring_count > ring + 1);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 60, 0) == 0);
    EXPECT(rmplr_sampler_set_fx(&app->sampler, RMPLR_FX_DELAY) == 0);
    app->sampler.send_delay[0] = 127;
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 72, 127) == 0);
    block = calloc(1800, sizeof *block);
    EXPECT(block != NULL);
    rmplr_app_render(app, block, 64, 22050);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 72, 0) == 0);
    rmplr_app_render(app, block + 64, 1700, 22050);
    EXPECT(peak_of(block + 1500, 120) > 100);
    free(block);
    rmplr_app_free(app);
    free(app);
}

static void test_overdub_arp_and_save(void) {
    RmplrApp *app = new_app();
    uint8_t blob[3840];
    int16_t block[32];
    int part_patch[4];
    int i;
    bind_synth(app);
    EXPECT(rmplr_seq_set_bars(&app->seq, 4) == 0);
    EXPECT(rmplr_seq_set_bars(&app->seq, 3) != 0);
    EXPECT(rmplr_ui_control(app, UI_REC, 0, 0) == 0);
    EXPECT(app->seq.loop_locked == 1);
    EXPECT(app->seq.loop_bars == 4);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 64, 90) == 0);
    EXPECT(app->seq.loop_track[0].count == 2);
    EXPECT(app->seq.loop_track[0].ev[0].note == 60);
    EXPECT(app->seq.loop_track[0].ev[1].note == 64);
    EXPECT(rmplr_ui_control(app, UI_REC, 0, 0) == 0);
    EXPECT(rmplr_ui_control(app, UI_REC, 0, 0) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 67, 80) == 0);
    EXPECT(app->seq.loop_track[0].count == 3);
    EXPECT(rmplr_ui_control(app, UI_UNDO, 0, 0) == 0);
    EXPECT(app->seq.loop_track[0].count == 2);
    EXPECT(app->seq.loop_track[0].ev[0].note == 60);
    EXPECT(rmplr_ui_control(app, UI_CLEAR, 0, 0) == 0);
    EXPECT(app->seq.loop_track[0].count == 2);
    EXPECT(rmplr_ui_control(app, UI_CLEAR, 0, 0) == 0);
    EXPECT(app->seq.loop_track[0].count == 0);

    EXPECT(rmplr_ui_control(app, UI_REC, 0, 0) == 0);
    app->seq.recording = 0;
    EXPECT(rmplr_ui_control(app, UI_REC, 0, 0) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 110) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 60, 0) == 0);
    EXPECT(app->seq.loop_track[0].count == 1);
    EXPECT(app->seq.loop_track[0].ev[0].dur > 0);
    EXPECT(rmplr_ui_control(app, UI_SEQ_TOGGLE, 0, 0) == 0);
    EXPECT(rmplr_ui_control(app, UI_SEQ_TOGGLE, 0, 0) == 0);
    rmplr_seq_poll(app);
    rmplr_app_render(app, block, 4, 22050);
    EXPECT(active_notes(app, 60) >= 1);
    EXPECT(peak_of(block, 4) > 1000);

    app->seq.loop_track[0].count = 0;
    app->seq.recording = 1;
    app->seq.playing = 1;
    EXPECT(rmplr_ui_control(app, UI_ARP, 0, 0) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 67, 100) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 64, 100) == 0);
    EXPECT(app->seq.loop_track[0].count == 0);
    rmplr_seq_poll(app);
    app->clock += rmplr_arp_step_samples(&app->arp, 0, 22050, app->seq.bpm);
    rmplr_seq_poll(app);
    EXPECT(app->seq.loop_track[0].count >= 2);
    EXPECT(app->seq.loop_track[0].ev[0].note == 60);
    EXPECT(app->seq.loop_track[0].ev[1].note == 64);

    EXPECT(rmplr_ui_control(app, UI_HOME, 0, 0) == 0);
    app->fx.note[0].probability = 0;
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 72, 100) == 0);
    rmplr_app_render(app, block, 4, 22050);
    EXPECT(active_notes(app, 72) == 0);
    app->fx.note[0].probability = 100;
    app->fx.note[0].transpose = 12;
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 50, 100) == 0);
    rmplr_app_render(app, block, 4, 22050);
    EXPECT(active_notes(app, 62) == 1);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 50, 0) == 0);

    for (i = 0; i < 4; i++) part_patch[i] = app->part_patch[i];
    app->save_buf = blob;
    app->save_cap = (int)sizeof blob;
    EXPECT(rmplr_ui_control(app, UI_SAVE, 0, 0) == 0);
    EXPECT(app->save_len > 32);
    EXPECT(app->save_len <= 3840);
    app->seq.loop_track[0].count = 0;
    app->part_patch[0] = -1;
    EXPECT(rmplr_seq_import(&app->seq, app->part_patch, blob, app->save_len) == 0);
    EXPECT(app->part_patch[0] == part_patch[0]);
    EXPECT(app->seq.loop_track[0].count >= 2);
    rmplr_app_free(app);
    free(app);
}

static void test_part_keeps_playing(void) {
    RmplrApp *app = new_app();
    int16_t block[32];
    bind_synth(app);
    app->bank.count = 2;
    fill_patch(&app->bank.patches[1], "synth_note_bass_almostthere", "Bass AlmostThere");
    app->bank.patches[1].oneshot = 0;
    app->bank.loops[0][0].start = 0;
    app->bank.loops[0][0].end = 8;
    app->bank.loops[0][0].mode = RMPLR_LOOP_FORCE_LOOP;
    rmplr_app_reindex(app);
    EXPECT(rmplr_ui_control(app, UI_PART, 0, 0) == 0);
    EXPECT(rmplr_ui_control(app, UI_NOTE_ON, 60, 100) == 0);
    EXPECT(rmplr_ui_control(app, UI_PART, 1, 0) == 0);
    EXPECT(rmplr_app_focus_id(app, "synth_note_bass_almostthere") == 1);
    EXPECT(app->part_patch[0] == 0);
    EXPECT(app->part_patch[1] == 1);
    rmplr_app_render(app, block, 32, 22050);
    EXPECT(active_notes(app, 60) == 1);
    EXPECT(peak_of(block, 32) > 1000);
    EXPECT(rmplr_ui_control(app, UI_NOTE_OFF, 60, 0) == 0);
    rmplr_app_render(app, block, 16, 22050);
    EXPECT(active_notes(app, 60) == 0);
    rmplr_app_free(app);
    free(app);
}

int main(void) {
    test_pitch_and_envelope();
    test_layout();
    test_catalog();
    test_set_lock_and_empty_role();
    test_audio_ignores_recorder();
    test_extended_host_patch_is_silent();
    test_screens_and_sequence();
    test_loop_and_release();
    test_quiet_tail_loop_stays_loud();
    test_body_loop_skips_the_attack();
    test_four_part_loop();
    test_arp_walk();
    test_fx_echo_and_delay();
    test_overdub_arp_and_save();
    test_part_keeps_playing();
    printf("%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
