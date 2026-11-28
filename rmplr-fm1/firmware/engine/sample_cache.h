#ifndef RMPLR_SAMPLE_CACHE_H
#define RMPLR_SAMPLE_CACHE_H

#include <stddef.h>
#include <stdint.h>

#define RMPLR_ID_LEN 64
#define RMPLR_NAME_LEN 32
#define RMPLR_CAT_LEN 24
#define RMPLR_FAM_LEN 32
#define RMPLR_PATCH_MAX 48
#define RMPLR_BANK_MAGIC "RMB1"
#define RMPLR_BANK_VERSION 1

#define RMPLR_ROLE_NONE 0
#define RMPLR_ROLE_SYNTH 1
#define RMPLR_ROLE_BASS 2
#define RMPLR_ROLE_CHORD 3
#define RMPLR_ROLE_LEAD 4

#define RMPLR_PARTS 4

/* How a zone plays. A missing loop still sustains: the sampler loops a
 * slice of the body, not the attack. FORCE_SHOT and FORCE_GATE opt out. */
enum {
    RMPLR_PLAY_ONESHOT = 0,
    RMPLR_PLAY_GATED = 1,
    RMPLR_PLAY_LOOP = 2
};

enum {
    RMPLR_LOOP_AUTO = 0,
    RMPLR_LOOP_FORCE_SHOT = 1,
    RMPLR_LOOP_FORCE_GATE = 2,
    RMPLR_LOOP_FORCE_LOOP = 3
};

enum {
    RMPLR_LF_PROPOSED = 1,
    RMPLR_LF_WEAK = 2
};

/* One zone's loop, stored after the PCM so RMB1 v1 patch records stay 232 bytes.
 * start is inclusive, end is exclusive, both in zone frames. */
typedef struct RmplrLoopRec {
    uint32_t start;
    uint32_t end;
    uint16_t xfade;
    uint8_t mode;
    uint8_t flags;
} RmplrLoopRec;

typedef struct RmplrZoneRec {
    uint8_t root, low, high, pad;
    int16_t gain_q15;
    uint16_t pad2;
    uint32_t pcm_offset;
    uint32_t pcm_frames;
} RmplrZoneRec;

typedef struct RmplrPatchRec {
    char id[RMPLR_ID_LEN];
    char name[RMPLR_NAME_LEN];
    char category[RMPLR_CAT_LEN];
    char family[RMPLR_FAM_LEN];
    uint8_t role;
    uint8_t oneshot;
    uint8_t zone_count;
    uint8_t pad;
    int16_t level_q15;
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint16_t sustain_q15;
    uint16_t release_ms;
    uint16_t pad2;
    RmplrZoneRec zones[4];
} RmplrPatchRec;

typedef struct RmplrBank {
    uint16_t sample_rate;
    uint16_t count;
    uint32_t pcm_frames;
    uint32_t pcm_crc32;
    RmplrPatchRec patches[RMPLR_PATCH_MAX];
    RmplrLoopRec loops[RMPLR_PATCH_MAX][4];
    const int16_t *pcm;
    void *block;
} RmplrBank;

void rmplr_bank_reset(RmplrBank *bank);
int rmplr_bank_load(RmplrBank *bank, const char *path);
/* Map a resident RMB1 image. PCM stays in that image; nothing is copied but the patch records. */
int rmplr_bank_use(RmplrBank *bank, const uint8_t *data, size_t size);
void rmplr_bank_free(RmplrBank *bank);
int rmplr_bank_find(const RmplrBank *bank, const char *id);
const RmplrZoneRec *rmplr_zone_for(const RmplrPatchRec *patch, int note);
int rmplr_zone_index(const RmplrPatchRec *patch, int note);
/* FORCE_SHOT and FORCE_GATE opt out. Anything else sustains while held.
 * The patch ONESHOT flag does not. A sustain loop is a few periods of the
 * body, or a short steady slice. It does not retrigger the attack. */
int rmplr_zone_play(const RmplrPatchRec *patch, const RmplrLoopRec *loop);
/* Recorded points are usable when the span sits inside the zone and is not weak.
 * FORCE_LOOP is usable even with the weak flag. */
int rmplr_loop_points_ok(const RmplrLoopRec *loop, uint32_t frames);

#endif
