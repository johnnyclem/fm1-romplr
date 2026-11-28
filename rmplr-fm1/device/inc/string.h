/* Device stand-in for <string.h>. The JieLi clang has no hosted libc headers.
 * memset, memcpy and memcmp are felucca-bsp chip/libc.c (unsigned lengths, so
 * these match that definition in the unity build). The rest are device/str.c.
 */
#pragma once
#include <stddef.h>

void *memset(void *d, int c, unsigned n);
void *memcpy(void *d, const void *s, unsigned n);
int memcmp(const void *a, const void *b, unsigned n);
void *memmove(void *dst, const void *src, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strrchr(const char *s, int c);
