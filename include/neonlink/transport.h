#ifndef NEONLINK_TRANSPORT_H
#define NEONLINK_TRANSPORT_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NEONLINK_SOURCE_INTERNAL = 0,
    NEONLINK_SOURCE_ABLETON_LINK = 1
} neonlink_clock_source_t;

typedef enum {
    NEONLINK_STATE_DISABLED = 0,
    NEONLINK_STATE_SEARCHING,
    NEONLINK_STATE_CONNECTED,
    NEONLINK_STATE_DEGRADED
} neonlink_state_t;

typedef struct {
    neonlink_state_t state;
    uint8_t peer_count;
    uint32_t tempo_milli_bpm;
    uint64_t beat_phase_q32;
    uint32_t quantum;
    uint64_t monotonic_timestamp_us;
    bool transport_running;
    bool transport_supported;
} neonlink_snapshot_t;

/* Platform-specific Link calls belong in the adapter, never in the renderer. */
bool neonlink_init(void);
void neonlink_shutdown(void);
bool neonlink_enable(bool enabled);
bool neonlink_set_local_tempo(uint32_t milli_bpm);
bool neonlink_read_snapshot(neonlink_snapshot_t *out_snapshot);

#ifdef __cplusplus
}
#endif

#endif
