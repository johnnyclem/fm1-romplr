#ifndef RMPLR_SETS_H
#define RMPLR_SETS_H

#include <stdint.h>

#define RMPLR_SET_ROLES 4

typedef struct RmplrPoolItem {
    const char *id;
    uint8_t role;
    int16_t local_index;
} RmplrPoolItem;

typedef struct RmplrSet {
    char family[32];
    int part[RMPLR_SET_ROLES]; /* pool index, or -1 when that role is empty */
    int locked[RMPLR_SET_ROLES];
    int harmonic_verified; /* always 0: name matching is not harmonic analysis */
} RmplrSet;

uint32_t rmplr_rng_next(uint32_t *state);

/* Uniform among pool entries whose id starts with category + '_' when
 * category is non-NULL, skipping ids listed in exclude. Writes the pool
 * index. Returns -1 when nothing is eligible. */
int rmplr_select_patch(const RmplrPoolItem *pool, int count, const char *category,
                       const char *const *exclude, int exclude_count, uint32_t pick);

/* Family-matched Set. locked[role] is a pool index or -1.
 * A lock that is not in the chosen family fails and leaves *out unchanged.
 * family_filter NULL allows any family with at least two filled roles. */
int rmplr_generate_set(const RmplrPoolItem *pool, int count, const int locked[RMPLR_SET_ROLES],
                       const char *family_filter, uint32_t pick, RmplrSet *out, char *err, int err_cap);

#endif
