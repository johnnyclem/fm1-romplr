#include "sets.h"

#include "categories.h"

#include <string.h>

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

static void err_locked(char *err, int cap, const char *role, const char *family) {
    int i = 0;
    const char *parts[4];
    int p;
    if (!err || cap <= 0) return;
    parts[0] = "locked ";
    parts[1] = role ? role : "";
    parts[2] = " not present in ";
    parts[3] = family ? family : "";
    err[0] = 0;
    for (p = 0; p < 4; p++) {
        const char *s = parts[p];
        while (*s && i + 1 < cap) err[i++] = *s++;
    }
    err[i] = 0;
}

#define RMPLR_FAM_CAP 160
#define RMPLR_ROLE_LIST 128

uint32_t rmplr_rng_next(uint32_t *state) {
    uint32_t x = state && *state ? *state : 1u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0) x = 1;
    if (state) *state = x;
    return x;
}

static int excluded(const char *id, const char *const *exclude, int n) {
    int i;
    for (i = 0; i < n; i++) {
        if (exclude[i] && strcmp(exclude[i], id) == 0) return 1;
    }
    return 0;
}

static int has_category(const char *id, const char *category) {
    size_t n;
    if (!category || !category[0]) return 1;
    n = strlen(category);
    return strncmp(id, category, n) == 0 && id[n] == '_';
}

int rmplr_select_patch(const RmplrPoolItem *pool, int count, const char *category,
                       const char *const *exclude, int exclude_count, uint32_t pick) {
    int matches[2048];
    int n = 0;
    int i;
    if (!pool || count < 0) return -1;
    if (count > 2048) count = 2048;
    for (i = 0; i < count; i++) {
        if (!pool[i].id) continue;
        if (!has_category(pool[i].id, category)) continue;
        if (excluded(pool[i].id, exclude, exclude_count)) continue;
        matches[n++] = i;
    }
    if (n == 0) return -1;
    return matches[pick % (uint32_t)n];
}

int rmplr_generate_set(const RmplrPoolItem *pool, int count, const int locked[RMPLR_SET_ROLES],
                       const char *family_filter, uint32_t pick, RmplrSet *out, char *err, int err_cap) {
    typedef struct {
        char family[32];
        uint8_t mask;
    } Fam;
    Fam fams[RMPLR_FAM_CAP];
    int nfam = 0;
    int choices[RMPLR_FAM_CAP];
    int nchoice = 0;
    int i, role;
    const char *chosen;
    uint16_t lists[RMPLR_SET_ROLES][RMPLR_ROLE_LIST];
    uint8_t list_n[RMPLR_SET_ROLES];
    RmplrSet next;
    if (err && err_cap > 0) err[0] = 0;
    if (!pool || !out || count <= 0) return -1;
    memset(&next, 0, sizeof next);
    for (role = 0; role < RMPLR_SET_ROLES; role++) {
        next.part[role] = -1;
        next.locked[role] = locked ? locked[role] : -1;
    }
    for (i = 0; i < count; i++) {
        char family[32];
        int found = -1;
        int r;
        if (!pool[i].id || pool[i].role == 0) continue;
        rmplr_family_of(pool[i].id, family, (int)sizeof family);
        if (!family[0]) continue;
        if (family_filter && family_filter[0] && strcmp(family, family_filter) != 0) continue;
        for (r = 0; r < nfam; r++) {
            if (strcmp(fams[r].family, family) == 0) { found = r; break; }
        }
        if (found < 0) {
            if (nfam >= RMPLR_FAM_CAP) continue;
            found = nfam++;
            memset(&fams[found], 0, sizeof fams[found]);
            copy_cap(fams[found].family, (int)sizeof fams[found].family, family);
        }
        if (pool[i].role >= 1 && pool[i].role <= 4)
            fams[found].mask = (uint8_t)(fams[found].mask | (1u << (pool[i].role - 1)));
    }
    for (i = 0; i < nfam; i++) {
        int bits = 0;
        uint8_t m = fams[i].mask;
        while (m) { bits += m & 1; m >>= 1; }
        if (bits >= 2) choices[nchoice++] = i;
    }
    if (nchoice == 0) {
        if (err && err_cap > 0) copy_cap(err, err_cap, "no candidate families");
        return -1;
    }
    chosen = fams[choices[pick % (uint32_t)nchoice]].family;
    copy_cap(next.family, (int)sizeof next.family, chosen);
    memset(list_n, 0, sizeof list_n);
    for (i = 0; i < count; i++) {
        char family[32];
        int r;
        if (!pool[i].id || pool[i].role < 1 || pool[i].role > 4) continue;
        rmplr_family_of(pool[i].id, family, (int)sizeof family);
        if (strcmp(family, chosen) != 0) continue;
        r = pool[i].role - 1;
        if (list_n[r] < RMPLR_ROLE_LIST) lists[r][list_n[r]++] = (uint16_t)i;
    }
    for (role = 0; role < RMPLR_SET_ROLES; role++) {
        int lock = locked ? locked[role] : -1;
        if (lock >= 0) {
            int ok = 0;
            int k;
            if (lock >= count || !pool[lock].id) {
                if (err && err_cap) err_locked(err, err_cap, rmplr_role_name(role + 1), chosen);
                return -1;
            }
            for (k = 0; k < list_n[role]; k++) if (lists[role][k] == lock) ok = 1;
            if (!ok) {
                if (err && err_cap) err_locked(err, err_cap, rmplr_role_name(role + 1), chosen);
                return -1;
            }
            next.part[role] = lock;
        } else if (list_n[role] == 0) {
            next.part[role] = -1;
        } else {
            uint32_t offset = pick + (uint32_t)role * 17u;
            next.part[role] = lists[role][offset % list_n[role]];
        }
    }
    next.harmonic_verified = 0;
    *out = next;
    return 0;
}
