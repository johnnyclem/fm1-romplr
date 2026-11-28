#ifndef RMPLR_PLATFORM_H
#define RMPLR_PLATFORM_H

/* FM-1 platform contract.
 *
 * The audio callback may call rmplr_sampler_render() and nothing else.
 * Patch loads, bank swaps, file IO, and the MIDI recorder run on the
 * control thread. Felucca's render block is at most 32 frames
 * (Felucca-Engines CTL). Pass the rate reported by felucca-bsp
 * boards/fm1 fm1_audio.h. This tree does not include that BSP.
 *
 * Controls we bind, using the labels on the FM-1 panel:
 *   knob 1   patch of the selected instrument
 *   knob 2   category
 *   knob 3   instrument (synth, bass, chord, lead)
 *   FX SEL ENV LFO   the four instruments, each with its own patch and track
 *   HOME     home: the four instruments
 *   ARP      arp mode, ascending, locked to the loop clock
 *   SEQ      sequencer page
 *   REC      arm or stop the 4-track loop on the selected instrument
 *   PLAY     start or stop the loop
 *   GLO      cycle FX: off, MIDI echo, delay, room
 *   hold EDIT  random patch on the selected instrument
 *   EDIT + part  lock that Set part
 *   SAVE     generate Set and arm all four instruments
 *   keys     notes, low to high, 27 keys, base C3
 *   OCT+/-   octave
 *
 * Install is a .fwsc package through Felucca's installer, after a backup.
 * See docs/FLASH_LAYOUT.md. Nothing in this tree writes a device.
 */

#define RMPLR_KEY_COUNT 27
#define RMPLR_KEY_BASE 48
#define RMPLR_AUDIO_BLOCK 32

#endif
