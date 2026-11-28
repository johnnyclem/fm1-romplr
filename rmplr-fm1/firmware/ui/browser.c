#include "model.h"

#include "../library/categories.h"
#include "../platform/platform.h"

#include <stdio.h>
#include <string.h>

static const char *k_role[] = {"SYNTH", "BASS", "CHORD", "LEAD"};

static const char *patch_name(const RmplrApp *app, int pool_index) {
    if (pool_index < 0 || pool_index >= app->pool_count) return "-";
    if (app->pool[pool_index].local_index >= 0) {
        const char *name = app->bank.patches[app->pool[pool_index].local_index].name;
        if (name[0]) return name;
    }
    return app->pool[pool_index].id ? app->pool[pool_index].id : "—";
}

static int part_pool(const RmplrApp *app, int part) {
    int local;
    int i;
    if (part < 0 || part >= RMPLR_PARTS) return -1;
    local = app->part_patch[part];
    if (local < 0) return -1;
    for (i = 0; i < app->pool_count; i++) {
        if (app->pool[i].local_index == local) return i;
    }
    return -1;
}

int rmplr_ui_text(const RmplrApp *app, char *buf, int cap) {
    int n = 0;
    if (!app || !buf || cap < 16) return -1;
    buf[0] = 0;
    if (app->view == RMPLR_VIEW_HOME) {
        int r;
        const char *id = (app->browse >= 0 && app->browse < app->pool_count) ? app->pool[app->browse].id : "";
        char cat[RMPLR_CAT_LEN];
        rmplr_category_of(id, cat, (int)sizeof cat);
        n = snprintf(buf, (size_t)cap, "RmPLR / HOME\n%s\n%s\n%s\n",
                     app->home_detail ? "PATCH" : "LIBRARY",
                     app->mode ? "EXTENDED" : "STANDALONE",
                     cat[0] ? cat : "ALL");
        for (r = 0; r < 4 && n > 0 && n < cap; r++) {
            int idx = part_pool(app, r);
            const char *mark = r == app->part ? ">" : " ";
            n += snprintf(buf + n, (size_t)(cap - n), "%s%s %s\n", mark, k_role[r],
                          idx >= 0 ? patch_name(app, idx) : "empty");
        }
        if (n > 0 && n < cap)
            n += snprintf(buf + n, (size_t)(cap - n), "FX %s\n", rmplr_fx_name(app->fx.mode));
    } else if (app->view == RMPLR_VIEW_ARP) {
        n = snprintf(buf, (size_t)cap,
                     "ARP\n%s\n%s\nHELD %d\nPART %s\n%s\n",
                     app->arp.enabled[app->part & 3] ? "ON" : "OFF",
                     rmplr_arp_pattern_name(app->arp.pattern[app->part & 3]),
                     rmplr_arp_held(&app->arp),
                     k_role[app->part & 3],
                     app->seq.playing ? "PLAY" : "STOP");
    } else if (app->view == RMPLR_VIEW_SEQ) {
        int s;
        char grid[RMPLR_SEQ_STEPS + 1];
        int part = app->part & 3;
        for (s = 0; s < RMPLR_SEQ_STEPS; s++)
            grid[s] = app->seq.step[part][s].on ? '*' : '.';
        grid[RMPLR_SEQ_STEPS] = 0;
        n = snprintf(buf, (size_t)cap,
                     "SEQ\n%s\n%d BPM\n%s\n%s\n",
                     app->seq.playing ? "PLAY" : "STOP",
                     app->seq.bpm,
                     grid,
                     k_role[part]);
    } else {
        n = snprintf(buf, (size_t)cap,
                     "REC\n%s\nLOOP %d\nTAKE %u / %d\n%s\n%s\n",
                     app->seq.recording ? "ARMED" : "STOP",
                     app->seq.loop_bars > 0 ? app->seq.loop_bars : 4,
                     app->rec.take_count, RMPLR_REC_CAP,
                     app->seq.playing ? "PLAY" : "STOP",
                     app->status);
    }
    if (n < 0 || n >= cap) {
        buf[cap - 1] = 0;
        return -1;
    }
    return n;
}
