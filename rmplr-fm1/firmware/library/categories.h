#ifndef RMPLR_CATEGORIES_H
#define RMPLR_CATEGORIES_H

/* Role and family follow rmplr/core catalog.rs.
 * A shared family name is not a claim of a shared key or tempo.
 */

int rmplr_role_of(const char *patch_id);
/* Writes a family token, or an empty string when none remains. Returns 0. */
int rmplr_family_of(const char *patch_id, char *out, int out_cap);
int rmplr_category_of(const char *patch_id, char *out, int out_cap);
const char *rmplr_role_name(int role);

#endif
