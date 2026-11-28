#include "../performance/dispatch.h"
#include "../platform/fm1_glue.h"
#include "../ui/model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int write_wav(const char *path, const int16_t *pcm, unsigned frames, unsigned rate) {
    FILE *f = fopen(path, "wb");
    unsigned data = frames * 2u;
    unsigned riff = 36u + data;
    uint8_t hdr[44];
    if (!f) return -1;
    memset(hdr, 0, sizeof hdr);
    memcpy(hdr, "RIFF", 4);
    memcpy(hdr + 4, &riff, 4);
    memcpy(hdr + 8, "WAVEfmt ", 8);
    hdr[16] = 16;
    hdr[20] = 1;
    hdr[22] = 1;
    memcpy(hdr + 24, &rate, 4);
    {
        unsigned byte_rate = rate * 2u;
        memcpy(hdr + 28, &byte_rate, 4);
    }
    hdr[32] = 2;
    hdr[34] = 16;
    memcpy(hdr + 36, "data", 4);
    memcpy(hdr + 40, &data, 4);
    fwrite(hdr, 1, 44, f);
    fwrite(pcm, 2, frames, f);
    fclose(f);
    return 0;
}

static int peak_of(const int16_t *pcm, unsigned n) {
    int peak = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        int v = pcm[i] < 0 ? -pcm[i] : pcm[i];
        if (v > peak) peak = v;
    }
    return peak;
}

static void render_ms(RmplrApp *app, int16_t *dst, unsigned *pos, unsigned cap, unsigned ms) {
    unsigned need = (unsigned)app->bank.sample_rate * ms / 1000u;
    while (need && *pos < cap) {
        unsigned n = need > 64 ? 64 : need;
        if (*pos + n > cap) n = cap - *pos;
        rmplr_app_render(app, dst + *pos, n, app->bank.sample_rate);
        rmplr_seq_poll(app);
        *pos += n;
        need -= n;
    }
}

static const char *part_id(const RmplrApp *app, int role) {
    int idx = app->set.part[role];
    if (!app->has_set || idx < 0 || idx >= app->pool_count || !app->pool[idx].id) return "";
    return app->pool[idx].id;
}

int main(int argc, char **argv) {
    RmplrApp *app;
    const char *bank_path, *wav_path, *host_path;
    int16_t *pcm;
    unsigned cap, pos = 0, rate;
    int peak, i;
    char screen[2048];
    FILE *js;
    const char *guitar = "acoustic_note_guitar_almostthere";
    int locked_ok = 0;
    if (argc < 3) {
        fprintf(stderr, "usage: rmplr-fm1-host bank.rmb1 session.wav [host-bank.txt]\n");
        return 2;
    }
    bank_path = argv[1];
    wav_path = argv[2];
    host_path = argc > 3 ? argv[3] : NULL;
    app = calloc(1, sizeof *app);
    if (!app) return 1;
    rmplr_app_init(app);
    if (rmplr_app_load_bank(app, bank_path) != 0) {
        fprintf(stderr, "could not load %s\n", bank_path);
        free(app);
        return 1;
    }
    if (host_path && rmplr_app_load_host_ids(app, host_path) != 0) {
        fprintf(stderr, "could not read host bank %s\n", host_path);
        rmplr_app_free(app);
        free(app);
        return 1;
    }
    if (rmplr_app_focus_id(app, guitar) < 0) {
        fprintf(stderr, "compact bank has no %s\n", guitar);
        rmplr_app_free(app);
        free(app);
        return 1;
    }
    rate = app->bank.sample_rate;
    cap = rate * 4;
    pcm = calloc(cap, sizeof *pcm);
    if (!pcm) return 1;
    rmplr_rec_arm(&app->rec, 0);
    for (i = 0; i < 8; i++) {
        int key = (int[]){0, 4, 7, 12, 7, 4, 0, 12}[i];
        rmplr_ui_control(app, UI_KEY_DOWN, key, 100);
        render_ms(app, pcm, &pos, cap, 180);
        rmplr_ui_control(app, UI_KEY_UP, key, 0);
        render_ms(app, pcm, &pos, cap, 40);
    }
    rmplr_rec_stop(&app->rec);
    peak = peak_of(pcm, pos);
    if (rmplr_generate_set(app->pool, app->pool_count, (int[4]){-1, -1, -1, -1},
                           "almostthere", 1, &app->set, app->status, (int)sizeof app->status) != 0) {
        fprintf(stderr, "AlmostThere set failed: %s\n", app->status);
        free(pcm);
        rmplr_app_free(app);
        free(app);
        return 1;
    }
    app->has_set = 1;
    app->view = RMPLR_VIEW_HOME;
    app->part = 3;
    rmplr_ui_control(app, UI_LOCK, 0, 0);
    app->part = 2;
    rmplr_ui_control(app, UI_REROLL, 0, 0);
    locked_ok = strcmp(part_id(app, 3), guitar) == 0;
    {
        char mid[512];
        snprintf(mid, sizeof mid, "%s", wav_path);
        {
            char *dot = strrchr(mid, '.');
            if (dot) snprintf(dot, (size_t)(sizeof mid - (size_t)(dot - mid)), ".mid");
            else strncat(mid, ".mid", sizeof mid - strlen(mid) - 1);
        }
        rmplr_rec_write_smf(&app->rec, mid, 120, 0);
    }
    if (write_wav(wav_path, pcm, pos, rate) != 0) {
        fprintf(stderr, "could not write %s\n", wav_path);
        free(pcm);
        rmplr_app_free(app);
        free(app);
        return 1;
    }
    printf("bank %u patches, %u Hz, peak %d\n", app->bank.count, rate, peak);
    for (i = 0; i < 4; i++) {
        app->view = i;
        rmplr_ui_text(app, screen, (int)sizeof screen);
        fputs(screen, stdout);
        fputc('\n', stdout);
    }
    {
        char json_path[512];
        snprintf(json_path, sizeof json_path, "%s", wav_path);
        {
            char *dot = strrchr(json_path, '.');
            if (dot) snprintf(dot, (size_t)(sizeof json_path - (size_t)(dot - json_path)), ".json");
        }
        js = fopen(json_path, "w");
        if (!js) {
            free(pcm);
            rmplr_app_free(app);
            free(app);
            return 1;
        }
        fprintf(js,
                "{\n"
                "  \"patch\": \"%s\",\n"
                "  \"peak\": %d,\n"
                "  \"voices\": %d,\n"
                "  \"take_events\": %u,\n"
                "  \"set_family\": \"%s\",\n"
                "  \"lead\": \"%s\",\n"
                "  \"lead_locked\": %s,\n"
                "  \"bank_patches\": %u,\n"
                "  \"pool\": %d,\n"
                "  \"sample_rate\": %u,\n"
                "  \"flashed\": false\n"
                "}\n",
                guitar, peak, RMPLR_VOICES, app->rec.take_count, app->set.family,
                part_id(app, 3), locked_ok ? "true" : "false",
                app->bank.count, app->pool_count, rate);
        fclose(js);
    }
    free(pcm);
    rmplr_app_free(app);
    free(app);
    if (peak < 1000 || !locked_ok) {
        fprintf(stderr, "session was silent or the locked lead moved (peak %d locked %d)\n", peak, locked_ok);
        return 1;
    }
    return 0;
}
