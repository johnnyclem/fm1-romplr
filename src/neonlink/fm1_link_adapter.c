#include "neonlink/transport.h"
#include "plat.h"

/*
 * fm1-base Link adapter.
 *
 * All functions in this file are called from the platform main loop or other
 * non-audio context. Never call this adapter from app_render().
 *
 * Link time uses microseconds; beat positions use micro-beats (1,000,000 per
 * quarter note); tempo is microseconds per beat. Conversion to the public
 * milli-BPM snapshot happens here so the rest of the app has one stable unit.
 */

#define NEONLINK_DEFAULT_MPB       500000
#define NEONLINK_MIN_MILLI_BPM     20000u
#define NEONLINK_MAX_MILLI_BPM     300000u
#define NEONLINK_MICROBEATS_PER_QN 1000000LL
#define NEONLINK_US_PER_MINUTE     60000000LL

static int s_initialized;
static int s_enabled;

bool neonlink_init(void)
{
    if (!s_initialized) {
        plat_link_set_tempo(NEONLINK_DEFAULT_MPB);
        s_initialized = 1;
    }
    return true;
}

void neonlink_shutdown(void)
{
    if (s_enabled) {
        plat_link_enable(0);
        s_enabled = 0;
    }
}

bool neonlink_enable(bool enabled)
{
    if (!s_initialized && !neonlink_init())
        return false;

    plat_link_enable(enabled ? 1 : 0);
    s_enabled = enabled ? 1 : 0;
    return true;
}

bool neonlink_set_local_tempo(uint32_t milli_bpm)
{
    int64_t mpb;

    if (milli_bpm < NEONLINK_MIN_MILLI_BPM ||
        milli_bpm > NEONLINK_MAX_MILLI_BPM)
        return false;

    /* milli-BPM -> microseconds per beat. */
    mpb = (NEONLINK_US_PER_MINUTE * 1000LL) / (int64_t)milli_bpm;
    if (mpb <= 0 || mpb > INT32_MAX)
        return false;

    plat_link_set_tempo((int32_t)mpb);
    return true;
}

bool neonlink_read_snapshot(neonlink_snapshot_t *out_snapshot)
{
    int64_t now_us;
    int64_t beat_ub;
    int64_t phase_ub;
    int32_t mpb;
    uint32_t peers;

    if (out_snapshot == 0)
        return false;

    out_snapshot->state = s_enabled ? NEONLINK_STATE_SEARCHING
                                    : NEONLINK_STATE_DISABLED;
    out_snapshot->peer_count = 0;
    out_snapshot->tempo_milli_bpm = 0;
    out_snapshot->beat_phase_q32 = 0;
    out_snapshot->quantum = 4;
    out_snapshot->monotonic_timestamp_us = 0;
    out_snapshot->transport_running = false;
    out_snapshot->transport_supported = false;

    if (!s_enabled || !plat_link_on())
        return true;

    now_us = plat_link_now();
    peers = plat_link_peers();
    mpb = plat_link_mpb();
    beat_ub = plat_link_beat_at(now_us);

    out_snapshot->state = peers ? NEONLINK_STATE_CONNECTED
                                : NEONLINK_STATE_SEARCHING;
    out_snapshot->peer_count = peers > 255u ? 255u : (uint8_t)peers;
    if (mpb > 0)
        out_snapshot->tempo_milli_bpm =
            (uint32_t)((NEONLINK_US_PER_MINUTE * 1000LL) / (int64_t)mpb);

    if (beat_ub >= 0) {
        phase_ub = plat_link_phase(beat_ub, NEONLINK_MICROBEATS_PER_QN);
        if (phase_ub >= 0) {
            out_snapshot->beat_phase_q32 =
                ((uint64_t)phase_ub << 32) /
                (uint64_t)NEONLINK_MICROBEATS_PER_QN;
        }
    }

    out_snapshot->monotonic_timestamp_us = (uint64_t)now_us;
    out_snapshot->transport_running = plat_link_playing() ? true : false;
    out_snapshot->transport_supported = true;
    return true;
}
