#include "sample_cache.h"

#include <string.h>

#ifndef RMPLR_DEVICE
#include <stdio.h>
#include <stdlib.h>
#endif

_Static_assert(sizeof(RmplrZoneRec) == 16, "zone record layout");
_Static_assert(sizeof(RmplrPatchRec) == 232, "patch record layout");
_Static_assert(sizeof(RmplrLoopRec) == 12, "loop record layout");

static uint32_t crc32_ieee(const void *data, size_t len) {
    const uint8_t *p = data;
    uint32_t crc = 0xffffffffu;
    size_t i;
    int b;
    for (i = 0; i < len; i++) {
        crc ^= p[i];
        for (b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xedb88320u & mask);
        }
    }
    return ~crc;
}

void rmplr_bank_reset(RmplrBank *bank) {
    memset(bank, 0, sizeof *bank);
}

void rmplr_bank_free(RmplrBank *bank) {
#ifndef RMPLR_DEVICE
    free(bank->block);
#endif
    rmplr_bank_reset(bank);
}

const RmplrZoneRec *rmplr_zone_for(const RmplrPatchRec *patch, int note) {
    int index = rmplr_zone_index(patch, note);
    if (index < 0) return NULL;
    return &patch->zones[index];
}

int rmplr_zone_index(const RmplrPatchRec *patch, int note) {
    uint8_t i;
    if (!patch || note < 0 || note > 127) return -1;
    for (i = 0; i < patch->zone_count && i < 4; i++) {
        if (note >= patch->zones[i].low && note <= patch->zones[i].high)
            return (int)i;
    }
    return -1;
}

static int loop_span_ok(const RmplrLoopRec *loop) {
    uint32_t span;
    if (!loop || loop->end <= loop->start) return 0;
    span = loop->end - loop->start;
    return span >= 8;
}

int rmplr_zone_play(const RmplrPatchRec *patch, const RmplrLoopRec *loop) {
    if (!patch) return RMPLR_PLAY_ONESHOT;
    if (loop && loop->mode == RMPLR_LOOP_FORCE_SHOT) return RMPLR_PLAY_ONESHOT;
    if (loop && loop->mode == RMPLR_LOOP_FORCE_GATE) return RMPLR_PLAY_GATED;
    /* A held note sustains. Recorded points are used when they are strong.
     * A missing or weak span still loops a slice of the body, not the attack. */
    return RMPLR_PLAY_LOOP;
}

int rmplr_loop_points_ok(const RmplrLoopRec *loop, uint32_t frames) {
    if (!loop_span_ok(loop) || loop->end > frames) return 0;
    if (loop->mode == RMPLR_LOOP_FORCE_SHOT || loop->mode == RMPLR_LOOP_FORCE_GATE)
        return 0;
    if (loop->mode == RMPLR_LOOP_FORCE_LOOP) return 1;
    if (loop->flags & RMPLR_LF_WEAK) return 0;
    return 1;
}

int rmplr_bank_find(const RmplrBank *bank, const char *id) {
    int i;
    if (!bank || !id) return -1;
    for (i = 0; i < bank->count; i++) {
        if (strcmp(bank->patches[i].id, id) == 0) return i;
    }
    return -1;
}

/* owned: block is a malloc the bank must free. Otherwise pcm points into data. */
static int bank_bind(RmplrBank *bank, const uint8_t *block, size_t size, int owned) {
    uint16_t version, count, rate, header_bytes;
    uint32_t pcm_frames, crc, flags;
    size_t patch_bytes, need;
    int i;
    if (size < 32 || memcmp(block, RMPLR_BANK_MAGIC, 4) != 0) return -1;
    memcpy(&version, block + 4, 2);
    memcpy(&rate, block + 6, 2);
    memcpy(&count, block + 8, 2);
    memcpy(&header_bytes, block + 10, 2);
    memcpy(&pcm_frames, block + 12, 4);
    memcpy(&crc, block + 16, 4);
    memcpy(&flags, block + 20, 4);
    (void)flags;
    if (version != RMPLR_BANK_VERSION || header_bytes != 32 || rate < 8000 ||
        count == 0 || count > RMPLR_PATCH_MAX) {
        return -1;
    }
    patch_bytes = (size_t)count * sizeof(RmplrPatchRec);
    need = 32u + patch_bytes + (size_t)pcm_frames * sizeof(int16_t);
    if (size < need) return -1;
    if (crc32_ieee(block + 32 + patch_bytes, (size_t)pcm_frames * sizeof(int16_t)) != crc)
        return -1;
    bank->sample_rate = rate;
    bank->count = count;
    bank->pcm_frames = pcm_frames;
    bank->pcm_crc32 = crc;
    memcpy(bank->patches, block + 32, patch_bytes);
    bank->pcm = (const int16_t *)(block + 32 + patch_bytes);
#ifndef RMPLR_DEVICE
    bank->block = owned ? (void *)block : NULL;
#else
    (void)owned;
    bank->block = NULL;
#endif
    for (i = 0; i < count; i++) {
        RmplrPatchRec *p = &bank->patches[i];
        uint8_t z;
        p->id[RMPLR_ID_LEN - 1] = 0;
        p->name[RMPLR_NAME_LEN - 1] = 0;
        p->category[RMPLR_CAT_LEN - 1] = 0;
        p->family[RMPLR_FAM_LEN - 1] = 0;
        if (p->zone_count > 4) return -2;
        for (z = 0; z < p->zone_count; z++) {
            uint64_t end = (uint64_t)p->zones[z].pcm_offset + p->zones[z].pcm_frames;
            if (p->zones[z].pcm_frames < 2 || end > pcm_frames) return -2;
        }
    }
    /* Optional LOOP trailer. A v1 bank without it leaves every zone unlooped. */
    {
        size_t loop_off = 32u + patch_bytes + (size_t)pcm_frames * sizeof(int16_t);
        if (size >= loop_off + 8 && memcmp(block + loop_off, "LOOP", 4) == 0) {
            uint16_t ver = 0, n = 0;
            size_t bytes;
            memcpy(&ver, block + loop_off + 4, 2);
            memcpy(&n, block + loop_off + 6, 2);
            bytes = (size_t)n * 4u * sizeof(RmplrLoopRec);
            if (ver == 1 && n == count && size >= loop_off + 8 + bytes)
                memcpy(bank->loops, block + loop_off + 8, bytes);
        }
    }
    return 0;
}

int rmplr_bank_use(RmplrBank *bank, const uint8_t *data, size_t size) {
    int rc;
    if (!bank) return -1;
    rmplr_bank_free(bank);
    if (!data || size < 32) return -1;
    rc = bank_bind(bank, data, size, 0);
    if (rc) rmplr_bank_reset(bank);
    return rc == 0 ? 0 : -1;
}

#ifndef RMPLR_DEVICE
int rmplr_bank_load(RmplrBank *bank, const char *path) {
    FILE *f;
    long size;
    uint8_t *block;
    int rc;
    rmplr_bank_free(bank);
    f = fopen(path, "rb");
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    size = ftell(f);
    if (size < 32) { fclose(f); return -1; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return -1; }
    block = malloc((size_t)size);
    if (!block) { fclose(f); return -1; }
    if (fread(block, 1, (size_t)size, f) != (size_t)size) {
        free(block);
        fclose(f);
        return -1;
    }
    fclose(f);
    rc = bank_bind(bank, block, (size_t)size, 1);
    if (rc) {
        free(block);
        rmplr_bank_reset(bank);
        return -1;
    }
    return 0;
}
#else
int rmplr_bank_load(RmplrBank *bank, const char *path) {
    (void)bank;
    (void)path;
    return -1;
}
#endif
