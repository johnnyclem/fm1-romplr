#ifndef RMPLR_MODEL_H
#define RMPLR_MODEL_H

#include "../engine/sampler.h"
#include "../library/sets.h"
#include "../performance/arp.h"
#include "../performance/fx.h"
#include "../performance/recorder.h"
#include "../performance/sequencer.h"

#ifndef RMPLR_DEVICE
#define RMPLR_POOL_MAX 2048
#else
#define RMPLR_POOL_MAX RMPLR_PATCH_MAX
#endif

enum {
    RMPLR_MODE_STANDALONE = 0,
    RMPLR_MODE_EXTENDED = 1
};

enum {
    RMPLR_VIEW_HOME = 0,
    RMPLR_VIEW_ARP = 1,
    RMPLR_VIEW_SEQ = 2,
    RMPLR_VIEW_REC = 3
};

enum {
    UI_VIEW_NEXT = 1,
    UI_PATCH_DELTA,
    UI_CATEGORY_DELTA,
    UI_PART,
    UI_RANDOM,
    UI_RANDOM_CATEGORY,
    UI_SET_GENERATE,
    UI_LOCK,
    UI_REROLL,
    UI_REC,
    UI_NOTE_ON,
    UI_NOTE_OFF,
    UI_KEY_DOWN,
    UI_KEY_UP,
    UI_OCTAVE,
    UI_MODE,
    UI_RETRO,
    UI_SEQ_TOGGLE,
    UI_FAVORITE,
    UI_RANDOM_FAV,
    UI_HOME,
    UI_ARP,
    UI_SEQ_PAGE,
    UI_FX,
    UI_UNDO,
    UI_CLEAR,
    UI_BARS,
    UI_SAVE
};

typedef struct RmplrApp {
    RmplrBank bank;
    RmplrSampler sampler;
    RmplrRecorder rec;
    RmplrSeq seq;
    RmplrArp arp;
    RmplrFx fx;
    RmplrSet set;
    int has_set;
    RmplrPoolItem pool[RMPLR_POOL_MAX];
    int pool_count;
    char *host_blob;
    char *host_line[RMPLR_POOL_MAX];
    int host_line_count;
    int mode;
    int view;
    int home_detail; /* HOME only: 0 library, 1 patch detail */
    int browse;
    uint8_t *save_buf;
    int save_cap;
    int save_len;
    int part;
    int part_patch[RMPLR_PARTS]; /* bank index, or -1 until that instrument has a patch */
    int octave;
    char category[RMPLR_CAT_LEN];
    char categories[32][RMPLR_CAT_LEN];
    int category_count;
    int category_index; /* -1 is all */
    uint32_t clock;
    uint32_t rng;
    uint8_t fav[RMPLR_POOL_MAX];
    char recent[8][RMPLR_ID_LEN];
    int recent_n;
    char status[96];
    char host_program[RMPLR_ID_LEN];
    int local_play;
} RmplrApp;

void rmplr_app_init(RmplrApp *app);
void rmplr_app_free(RmplrApp *app);
int rmplr_app_load_bank(RmplrApp *app, const char *path);
int rmplr_app_load_host_ids(RmplrApp *app, const char *bank_txt);
void rmplr_app_reindex(RmplrApp *app);
int rmplr_app_focus_id(RmplrApp *app, const char *id);
int rmplr_ui_control(RmplrApp *app, int ctrl, int a, int b);
void rmplr_app_render(RmplrApp *app, int16_t *out, unsigned frames, uint32_t rate);
int rmplr_ui_text(const RmplrApp *app, char *buf, int cap);

#endif
