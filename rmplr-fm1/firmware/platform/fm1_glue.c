#include "fm1_glue.h"

#include "platform.h"

void rmplr_fm1_fill_block(RmplrApp *app, int16_t *stereo, unsigned frames, uint32_t rate) {
    unsigned done = 0;
    if (!app || !stereo) return;
    while (done < frames) {
        int16_t mono[RMPLR_AUDIO_BLOCK];
        unsigned n = frames - done;
        unsigned i;
        if (n > RMPLR_AUDIO_BLOCK) n = RMPLR_AUDIO_BLOCK;
        rmplr_app_render(app, mono, n, rate);
        for (i = 0; i < n; i++) {
            stereo[(done + i) * 2] = mono[i];
            stereo[(done + i) * 2 + 1] = mono[i];
        }
        done += n;
    }
}
