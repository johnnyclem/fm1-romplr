#include "patches.h"

/* The bank loader in sample_cache.c owns patch records.
 * Role and family are derived from the patch id, not stored as authority
 * over the original patch.txt files. The compact bank still copies them
 * so the device can show them without rerunning the tokenizer. */
