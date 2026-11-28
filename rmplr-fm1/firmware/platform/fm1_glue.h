#ifndef RMPLR_FM1_GLUE_H
#define RMPLR_FM1_GLUE_H

#include "../ui/model.h"

/* Called from the audio DMA interrupt once the FM-1 BSP is linked.
 * Stereo out, left = right = the mono rompler. No recorder, no bank IO.
 * frames should be RMPLR_AUDIO_BLOCK (32), matching Felucca's CTL.
 */
void rmplr_fm1_fill_block(RmplrApp *app, int16_t *stereo, unsigned frames, uint32_t rate);

#endif
