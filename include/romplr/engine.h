#ifndef ROMPLR_ENGINE_H
#define ROMPLR_ENGINE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t romplr_patch_id_t;

typedef struct {
    uint8_t midi_channel;
    uint8_t note;
    uint8_t velocity;
    uint8_t part;
    uint64_t target_sample_frame;
} romplr_note_on_event_t;

typedef struct {
    uint8_t midi_channel;
    uint8_t note;
    uint8_t part;
    uint64_t target_sample_frame;
} romplr_note_off_event_t;

typedef struct {
    uint32_t sample_rate_hz;
    uint16_t block_frames;
    uint8_t output_channels;
} romplr_audio_config_t;

/* Engine contract; concrete limits follow hardware profiling. */
bool romplr_engine_init(const romplr_audio_config_t *config);
void romplr_engine_shutdown(void);
bool romplr_engine_request_patch(romplr_patch_id_t patch_id);
bool romplr_engine_note_on(const romplr_note_on_event_t *event);
bool romplr_engine_note_off(const romplr_note_off_event_t *event);
/* fm1-base app_render uses signed 32-bit stereo samples and a Q12 master gain. */
void romplr_engine_render(int32_t *interleaved_stereo_q23, uint32_t frames,
                          uint32_t master_q12);

#ifdef __cplusplus
}
#endif

#endif
