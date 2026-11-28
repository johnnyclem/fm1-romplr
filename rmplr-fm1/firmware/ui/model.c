#include "model.h"

#include "../library/categories.h"
#include "../performance/dispatch.h"
#include "../performance/keyboard.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *k_role_label[] = {"SYNTH", "BASS", "CHORD", "LEAD"};

static void remember(RmplrApp *app, const char *id) {
    int i;
    if (!id || !id[0]) return;
    for (i = 0; i < app->recent_n; i++) {
        if (strcmp(app->recent[i], id) == 0) return;
    }
    if (app->recent_n < 8) {
        snprintf(app->recent[app->recent_n], RMPLR_ID_LEN, "%s", id);
        app->recent_n++;
        return;
    }
    memmove(app->recent, app->recent + 1, sizeof app->recent[0] * 7);
    snprintf(app->recent[7], RMPLR_ID_LEN, "%s", id);
}

static void arm_part(RmplrApp *app, int part, int local) {
    if (part < 0 || part >= RMPLR_PARTS) return;
    app->part_patch[part] = local;
    rmplr_sampler_set_part(&app->sampler, part, local);
}

static void silence_arp(RmplrApp *app) {
    RmplrTrig tr;
    int n = rmplr_arp_stop(&app->arp, app->part, &tr, 1);
    if (n) rmplr_dispatch_part(app, tr.on, tr.note, tr.vel, tr.part, RMPLR_SRC_ARP);
}

static void sound_pool(RmplrApp *app, int pool_index) {
    const RmplrPoolItem *item;
    if (pool_index < 0 || pool_index >= app->pool_count) return;
    item = &app->pool[pool_index];
    app->browse = pool_index;
    remember(app, item->id);
    if (item->local_index >= 0) {
        if (rmplr_sampler_commit(&app->sampler, &app->bank, item->local_index) == 0) {
            app->local_play = item->local_index;
            arm_part(app, app->part, item->local_index);
            app->host_program[0] = 0;
            snprintf(app->status, sizeof app->status, "%s", item->id);
        }
        return;
    }
    arm_part(app, app->part, -1);
    if (!app->sampler.in_audio) app->sampler.patch_index = -1;
    app->local_play = -1;
    snprintf(app->host_program, sizeof app->host_program, "%s", item->id);
    snprintf(app->status, sizeof app->status, "HOST %s", item->id);
}

void rmplr_app_init(RmplrApp *app) {
    memset(app, 0, sizeof *app);
    rmplr_sampler_init(&app->sampler);
    rmplr_rec_init(&app->rec);
    rmplr_seq_init(&app->seq);
    rmplr_arp_init(&app->arp);
    rmplr_fx_init(&app->fx);
    app->local_play = -1;
    for (int i = 0; i < RMPLR_PARTS; i++) app->part_patch[i] = -1;
    app->category_index = -1;
    app->rng = 0x51f00d1u;
    app->part = 0;
    for (int i = 0; i < RMPLR_SET_ROLES; i++) {
        app->set.part[i] = -1;
        app->set.locked[i] = -1;
    }
    snprintf(app->status, sizeof app->status, "ready");
}

void rmplr_app_free(RmplrApp *app) {
    rmplr_bank_free(&app->bank);
    free(app->host_blob);
    app->host_blob = NULL;
}

static int pool_has_id(const RmplrApp *app, const char *id) {
    int i;
    for (i = 0; i < app->pool_count; i++) {
        if (app->pool[i].id && strcmp(app->pool[i].id, id) == 0) return 1;
    }
    return 0;
}

static void add_category(RmplrApp *app, const char *id) {
    char cat[RMPLR_CAT_LEN];
    int c;
    rmplr_category_of(id, cat, (int)sizeof cat);
    if (!cat[0]) return;
    for (c = 0; c < app->category_count; c++) {
        if (strcmp(app->categories[c], cat) == 0) return;
    }
    if (app->category_count < 32)
        snprintf(app->categories[app->category_count++], RMPLR_CAT_LEN, "%s", cat);
}

void rmplr_app_reindex(RmplrApp *app) {
    int i;
    app->pool_count = 0;
    app->category_count = 0;
    memset(app->fav, 0, sizeof app->fav);
    for (i = 0; i < app->bank.count && app->pool_count < RMPLR_POOL_MAX; i++) {
        RmplrPoolItem *item = &app->pool[app->pool_count];
        item->id = app->bank.patches[i].id;
        item->role = (uint8_t)rmplr_role_of(item->id);
        item->local_index = (int16_t)i;
        app->pool_count++;
        add_category(app, item->id);
    }
    if (app->mode == RMPLR_MODE_EXTENDED) {
        for (i = 0; i < app->host_line_count && app->pool_count < RMPLR_POOL_MAX; i++) {
            const char *line = app->host_line[i];
            if (!line || !line[0] || pool_has_id(app, line)) continue;
            app->pool[app->pool_count].id = line;
            app->pool[app->pool_count].role = (uint8_t)rmplr_role_of(line);
            app->pool[app->pool_count].local_index = -1;
            add_category(app, line);
            app->pool_count++;
        }
    }
}

int rmplr_app_load_bank(RmplrApp *app, const char *path) {
    int rc = rmplr_bank_load(&app->bank, path);
    if (rc == 0) rmplr_app_reindex(app);
    return rc;
}

int rmplr_app_load_host_ids(RmplrApp *app, const char *bank_txt) {
    FILE *f = fopen(bank_txt, "rb");
    long size;
    char *buf;
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    size = ftell(f);
    if (size < 0 || size > 8 * 1024 * 1024) { fclose(f); return -1; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return -1; }
    buf = malloc((size_t)size + 1);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    buf[size] = 0;
    free(app->host_blob);
    app->host_blob = buf;
    app->host_line_count = 0;
    {
        char *cursor = buf;
        while (*cursor && app->host_line_count < RMPLR_POOL_MAX) {
            char *line = cursor;
            char *nl = strchr(cursor, '\n');
            if (nl) { *nl = 0; cursor = nl + 1; }
            else cursor += strlen(cursor);
            if (line[0] && line[strlen(line) - 1] == '\r') line[strlen(line) - 1] = 0;
            if (line[0] && line[0] != '#') app->host_line[app->host_line_count++] = line;
            if (!nl) break;
        }
    }
    rmplr_app_reindex(app);
    return 0;
}

int rmplr_app_focus_id(RmplrApp *app, const char *id) {
    int i;
    for (i = 0; i < app->pool_count; i++) {
        if (app->pool[i].id && strcmp(app->pool[i].id, id) == 0) {
            sound_pool(app, i);
            return i;
        }
    }
    return -1;
}

static int browse_match(const RmplrApp *app, int index) {
    if (index < 0 || index >= app->pool_count || !app->pool[index].id) return 0;
    if (app->mode == RMPLR_MODE_STANDALONE && app->pool[index].local_index < 0) return 0;
    if (app->category_index >= 0 && app->category[0]) {
        size_t n = strlen(app->category);
        if (strncmp(app->pool[index].id, app->category, n) != 0 || app->pool[index].id[n] != '_')
            return 0;
    }
    return 1;
}

static void step_browse(RmplrApp *app, int delta) {
    int i, guard = 0;
    if (app->pool_count <= 0 || delta == 0) return;
    i = app->browse;
    do {
        i += delta > 0 ? 1 : -1;
        if (i >= app->pool_count) i = 0;
        if (i < 0) i = app->pool_count - 1;
        if (++guard > app->pool_count) return;
    } while (!browse_match(app, i));
    sound_pool(app, i);
}

static int random_from(RmplrApp *app, const RmplrPoolItem *pool, int count) {
    const char *exclude[8];
    int n = app->recent_n;
    int idx = -1;
    int i;
    if (count <= 0) return -1;
    for (i = 0; i < n && i < 8; i++) exclude[i] = app->recent[i];
    while (n >= 0) {
        idx = rmplr_select_patch(pool, count, NULL, n > 0 ? exclude : NULL, n, rmplr_rng_next(&app->rng));
        if (idx >= 0) return idx;
        n--;
    }
    return -1;
}

static uint32_t control_rate(const RmplrApp *app) {
    return app->sampler.bank_rate ? app->sampler.bank_rate : 22050u;
}

static void start_transport(RmplrApp *app) {
    app->seq.playing = 1;
    app->seq.active_step = -1;
    app->seq.next_clock = app->clock;
    app->seq.held_mask = 0;
    app->seq.playhead = 0;
    app->seq.loop_seen = app->clock;
    app->seq.loop_origin = app->clock;
    app->seq.loop_kick = 1;
}

static void play_current_part(RmplrApp *app) {
    int idx;
    if (!app->has_set) return;
    idx = app->set.part[app->part];
    if (idx >= 0) sound_pool(app, idx);
}

int rmplr_ui_control(RmplrApp *app, int ctrl, int a, int b) {
    if (!app || app->sampler.in_audio) return -1;
    switch (ctrl) {
    case UI_HOME:
        silence_arp(app);
        if (app->view == RMPLR_VIEW_HOME)
            app->home_detail = !app->home_detail;
        else {
            app->view = RMPLR_VIEW_HOME;
            app->home_detail = 0;
        }
        return 0;
    case UI_ARP:
        app->view = RMPLR_VIEW_ARP;
        app->part = app->part & 3;
        app->arp.on = 1;
        app->arp.enabled[app->part] = 1;
        app->arp.focus = app->part;
        app->arp.next_clock[app->part] = app->clock;
        if (!app->seq.playing) {
            app->seq.active_step = -1;
            app->seq.next_clock = app->clock;
        }
        snprintf(app->status, sizeof app->status, "arp %s",
                 rmplr_arp_pattern_name(app->arp.pattern[app->part]));
        return 0;
    case UI_SEQ_PAGE:
        silence_arp(app);
        app->view = RMPLR_VIEW_SEQ;
        return 0;
    case UI_FX:
        app->fx.mode = (app->fx.mode + 1) & 3;
        rmplr_sampler_set_fx(&app->sampler, app->fx.mode);
        snprintf(app->status, sizeof app->status, "%s", rmplr_fx_name(app->fx.mode));
        return 0;
    case UI_PATCH_DELTA:
        step_browse(app, a >= 0 ? 1 : -1);
        return 0;
    case UI_CATEGORY_DELTA: {
        app->category_index++;
        if (app->category_index >= app->category_count) app->category_index = -1;
        if (app->category_index < 0) app->category[0] = 0;
        else snprintf(app->category, sizeof app->category, "%s", app->categories[app->category_index]);
        if (!browse_match(app, app->browse)) step_browse(app, 1);
        return 0;
    }
    case UI_PART: {
        int local;
        int i;
        app->part = a & 3;
        local = app->part_patch[app->part];
        if (local < 0) local = app->sampler.patch_index;
        if (local >= 0) {
            for (i = 0; i < app->pool_count; i++) {
                if (app->pool[i].local_index == local) {
                    sound_pool(app, i);
                    return 0;
                }
            }
            arm_part(app, app->part, local);
        }
        snprintf(app->status, sizeof app->status, "%s", k_role_label[app->part]);
        return 0;
    }
    case UI_RANDOM:
    case UI_RANDOM_CATEGORY: {
        RmplrPoolItem filtered[RMPLR_POOL_MAX];
        int n = 0, i, idx;
        const char *cat = ctrl == UI_RANDOM_CATEGORY ? app->category : NULL;
        for (i = 0; i < app->pool_count; i++) {
            if (app->mode == RMPLR_MODE_STANDALONE && app->pool[i].local_index < 0) continue;
            if (cat && cat[0]) {
                size_t len = strlen(cat);
                if (strncmp(app->pool[i].id, cat, len) != 0 || app->pool[i].id[len] != '_') continue;
            }
            filtered[n++] = app->pool[i];
        }
        idx = random_from(app, filtered, n);
        if (idx < 0) {
            snprintf(app->status, sizeof app->status, "no eligible patches");
            return -1;
        }
        /* filtered is a copy; find the same id in the live pool. */
        for (i = 0; i < app->pool_count; i++) {
            if (app->pool[i].id == filtered[idx].id) {
                sound_pool(app, i);
                return 0;
            }
        }
        return -1;
    }
    case UI_RANDOM_FAV: {
        RmplrPoolItem favs[256];
        int n = 0, i, idx;
        for (i = 0; i < app->pool_count && n < 256; i++) {
            if (!app->fav[i]) continue;
            if (app->mode == RMPLR_MODE_STANDALONE && app->pool[i].local_index < 0) continue;
            favs[n++] = app->pool[i];
        }
        idx = random_from(app, favs, n);
        if (idx < 0) {
            snprintf(app->status, sizeof app->status, "no favorites");
            return -1;
        }
        for (i = 0; i < app->pool_count; i++) {
            if (app->pool[i].id == favs[idx].id) {
                sound_pool(app, i);
                return 0;
            }
        }
        return -1;
    }
    case UI_SET_GENERATE: {
        int locked[RMPLR_SET_ROLES];
        char err[96];
        int i;
        for (i = 0; i < RMPLR_SET_ROLES; i++) locked[i] = -1;
        if (rmplr_generate_set(app->pool, app->pool_count, locked, NULL,
                               rmplr_rng_next(&app->rng), &app->set, err, (int)sizeof err) != 0) {
            snprintf(app->status, sizeof app->status, "%s", err[0] ? err : "no set");
            return -1;
        }
        app->has_set = 1;
        app->view = RMPLR_VIEW_HOME;
        for (i = 0; i < RMPLR_SET_ROLES; i++) {
            int pool = app->set.part[i];
            int local = -1;
            if (pool >= 0 && pool < app->pool_count) local = app->pool[pool].local_index;
            arm_part(app, i, local);
        }
        play_current_part(app);
        return 0;
    }
    case UI_LOCK:
        if (!app->has_set) {
            snprintf(app->status, sizeof app->status, "no set");
            return -1;
        }
        if (app->set.locked[app->part] == app->set.part[app->part] && app->set.part[app->part] >= 0) {
            app->set.locked[app->part] = -1;
            snprintf(app->status, sizeof app->status, "unlock %s", k_role_label[app->part]);
        } else if (app->set.part[app->part] >= 0) {
            app->set.locked[app->part] = app->set.part[app->part];
            snprintf(app->status, sizeof app->status, "lock %s", k_role_label[app->part]);
        }
        return 0;
    case UI_REROLL: {
        int locked[RMPLR_SET_ROLES];
        int i;
        char err[96];
        RmplrSet next;
        if (!app->has_set) return -1;
        for (i = 0; i < RMPLR_SET_ROLES; i++) {
            if (i == app->part) locked[i] = -1;
            else if (app->set.locked[i] >= 0) locked[i] = app->set.locked[i];
            else locked[i] = app->set.part[i];
        }
        if (rmplr_generate_set(app->pool, app->pool_count, locked, app->set.family,
                               rmplr_rng_next(&app->rng), &next, err, (int)sizeof err) != 0) {
            snprintf(app->status, sizeof app->status, "%s", err[0] ? err : "reroll failed");
            return -1;
        }
        for (i = 0; i < RMPLR_SET_ROLES; i++) next.locked[i] = app->set.locked[i];
        next.locked[app->part] = -1;
        app->set = next;
        play_current_part(app);
        return 0;
    }
    case UI_REC: {
        int again = app->seq.loop_locked;
        silence_arp(app);
        app->view = RMPLR_VIEW_REC;
        if (app->seq.recording) {
            app->seq.recording = 0;
            rmplr_rec_stop(&app->rec);
            snprintf(app->status, sizeof app->status, "rec off");
        } else {
            if (!app->seq.playing) start_transport(app);
            rmplr_seq_loop_begin(&app->seq, app->part, control_rate(app), app->clock);
            /* The first pass replaces the MIDI take. Later passes overdub. */
            rmplr_rec_arm(&app->rec, (again || a) ? 1 : 0);
            app->seq.recording = 1;
            snprintf(app->status, sizeof app->status, "rec");
        }
        return 0;
    }
    case UI_UNDO:
        rmplr_seq_loop_undo(&app->seq, app->part);
        snprintf(app->status, sizeof app->status, "undo");
        return 0;
    case UI_CLEAR:
        if (rmplr_seq_loop_clear(&app->seq, app->part) > 0)
            snprintf(app->status, sizeof app->status, "cleared");
        else
            snprintf(app->status, sizeof app->status, "clear?");
        return 0;
    case UI_BARS:
        if (rmplr_seq_set_bars(&app->seq, a) != 0) return -1;
        snprintf(app->status, sizeof app->status, "%d bars", app->seq.loop_bars);
        return 0;
    case UI_SAVE: {
        int n = rmplr_seq_export(&app->seq, app->part_patch, app->save_buf, app->save_cap);
        if (n < 0) {
            snprintf(app->status, sizeof app->status, "save failed");
            return -1;
        }
        app->save_len = n;
        snprintf(app->status, sizeof app->status, "saved %d", n);
        return 0;
    }
    case UI_RETRO:
        rmplr_rec_retrospective(&app->rec);
        app->view = RMPLR_VIEW_REC;
        return 0;
    case UI_NOTE_ON:
        return rmplr_dispatch_note(app, 1, (uint8_t)a, (uint8_t)b);
    case UI_NOTE_OFF:
        return rmplr_dispatch_note(app, 0, (uint8_t)a, 0);
    case UI_KEY_DOWN: {
        int note = rmplr_key_note(a, app->octave);
        if (note < 0) return -1;
        return rmplr_dispatch_note(app, 1, (uint8_t)note, (uint8_t)(b ? b : 100));
    }
    case UI_KEY_UP: {
        int note = rmplr_key_note(a, app->octave);
        if (note < 0) return -1;
        return rmplr_dispatch_note(app, 0, (uint8_t)note, 0);
    }
    case UI_OCTAVE:
        app->octave += a >= 0 ? 1 : -1;
        if (app->octave > 4) app->octave = 4;
        if (app->octave < -3) app->octave = -3;
        return 0;
    case UI_MODE:
        app->mode = a ? RMPLR_MODE_EXTENDED : RMPLR_MODE_STANDALONE;
        rmplr_app_reindex(app);
        snprintf(app->status, sizeof app->status, "%s", app->mode ? "extended library" : "standalone");
        return 0;
    case UI_SEQ_TOGGLE:
        if (app->seq.playing) {
            RmplrTrig tr[16];
            int n = rmplr_seq_release(&app->seq, tr, RMPLR_SEQ_TRACKS);
            int i;
            app->seq.playing = 0;
            app->seq.recording = 0;
            rmplr_rec_stop(&app->rec);
            for (i = 0; i < n; i++)
                rmplr_dispatch_part(app, tr[i].on, tr[i].note, tr[i].vel, tr[i].part, RMPLR_SRC_SEQ);
            n = rmplr_seq_loop_release(&app->seq, tr, 16);
            for (i = 0; i < n; i++)
                rmplr_sampler_note(&app->sampler, tr[i].on, tr[i].note, tr[i].vel, tr[i].part);
            snprintf(app->status, sizeof app->status, "stop");
        } else {
            start_transport(app);
            snprintf(app->status, sizeof app->status, "play");
        }
        return 0;
    case UI_FAVORITE:
        if (app->browse >= 0 && app->browse < app->pool_count)
            app->fav[app->browse] = !app->fav[app->browse];
        return 0;
    default:
        return -1;
    }
}

void rmplr_app_render(RmplrApp *app, int16_t *out, unsigned frames, uint32_t rate) {
    rmplr_sampler_render(&app->sampler, out, frames, rate);
    app->clock += frames;
}
