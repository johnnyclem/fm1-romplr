/* Wide helpers for pi32v2 clang. The device link does not pull compiler-rt.
 * Every step here is a 32-bit operation, so these cannot call themselves. */
typedef unsigned int u32;
typedef int s32;
typedef unsigned long long u64;
typedef long long s64;

typedef union {
    u64 w;
    u32 h[2]; /* little-endian: h[0] low, h[1] high */
} Wide;

static Wide split(u64 a) {
    Wide u;
    u.w = a;
    return u;
}

static u64 join(u32 hi, u32 lo) {
    Wide u;
    u.h[0] = lo;
    u.h[1] = hi;
    return u.w;
}

u64 __ashldi3(u64 a, int n) {
    Wide s = split(a);
    u32 hi = s.h[1], lo = s.h[0];
    if (n <= 0) return a;
    if (n >= 64) return 0;
    if (n >= 32) return join(lo << (n - 32), 0);
    return join((hi << n) | (lo >> (32 - n)), lo << n);
}

u64 __lshrdi3(u64 a, int n) {
    Wide s = split(a);
    u32 hi = s.h[1], lo = s.h[0];
    if (n <= 0) return a;
    if (n >= 64) return 0;
    if (n >= 32) return join(0, hi >> (n - 32));
    return join(hi >> n, (lo >> n) | (hi << (32 - n)));
}

s64 __ashrdi3(s64 a, int n) {
    Wide s = split((u64)a);
    u32 hi = s.h[1], lo = s.h[0];
    if (n <= 0) return a;
    if (n >= 64) return a < 0 ? (s64)-1 : 0;
    if (n >= 32) {
        u32 sign = (u32)((s32)hi >> 31);
        return (s64)join(sign, (u32)((s32)hi >> (n - 32)));
    }
    return (s64)join((u32)((s32)hi >> n), (lo >> n) | (hi << (32 - n)));
}

static void mul32(u32 a, u32 b, u32 *lo, u32 *hi) {
    u32 a0 = a & 0xffffu, a1 = a >> 16;
    u32 b0 = b & 0xffffu, b1 = b >> 16;
    u32 p0 = a0 * b0;
    u32 p1 = a0 * b1;
    u32 p2 = a1 * b0;
    u32 p3 = a1 * b1;
    u32 mid = p1 + p2;
    u32 mid_c = mid < p1 ? 1u : 0u;
    u32 low = p0 + (mid << 16);
    *lo = low;
    *hi = p3 + (mid >> 16) + (low < p0 ? 1u : 0u) + (mid_c << 16);
}

u64 __muldi3(u64 a, u64 b) {
    Wide aa = split(a), bb = split(b);
    u32 lo, hi, lo2, hi2;
    mul32(aa.h[0], bb.h[0], &lo, &hi);
    mul32(aa.h[0], bb.h[1], &lo2, &hi2);
    hi += lo2;
    mul32(aa.h[1], bb.h[0], &lo2, &hi2);
    hi += lo2;
    (void)hi2;
    return join(hi, lo);
}
