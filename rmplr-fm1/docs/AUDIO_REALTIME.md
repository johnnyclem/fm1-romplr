# Audio thread

Live notes must keep sounding when the recorder is full, when a bank file is
being prepared, and when a Set is rebuilt.

## Who may do what

`rmplr_sampler_render` and `rmplr_fm1_fill_block` are the audio path.

They may read the current patch index, drain the note queue, and add into
the output buffer. They do not allocate, open files, parse patches, build a
Set, or write the MIDI log.

`rmplr_sampler_commit`, `rmplr_dispatch_note`, `rmplr_seq_poll`, and
`rmplr_ui_control` refuse to run while `in_audio` is set. The host tests
cover that refusal, and they cover a full 512-event take that still leaves
a new note audible.

## Notes

The control thread pushes note-on and note-off into a 64-slot queue. The
callback drains it at the start of the block. A full queue drops the new
note and counts it. The MIDI log is updated from the control thread, so a
full take does not take that path.

Patch changes publish a patch index. Sounding voices keep the PCM pointer
they started with. The bank image is not freed while the callback can see
it. Load and free happen before audio starts, or after it has stopped.

## Block and rate

Felucca's engine block is 32 frames. `rmplr_fm1_fill_block` renders that
many, then copies mono to both stereo channels. Pass the rate the board
actually runs. The speed math is `2^((note-root)/12) * bank_rate / out_rate`.
The compact bank is 22,050 Hz. A 44,100 Hz device callback is a supported
rate, not a second sample store.

## Capture

The recorder stores 512 events: a retrospective ring, and a take when armed.
Export to a Standard MIDI file happens off the callback. WAV of a
performance is rendered by the host from that MIDI, or by the host session
while it plays. On-device audio bounce is not part of this build.

Sample playback, sequencer playback, and arp playback use the same voice
engine. The sequencer, the arp, and the MIDI echo are polled from the
control loop after a block, not from inside the callback. A live note is
queued for the engine immediately. The loop records that event afterward
and never waits on the audio thread.

Loop playback posts straight to the sampler. It does not record again and
it does not run the arp or the note FX a second time. Step-grid playback
still goes through the dispatcher. A track that already holds loop events
leaves the step grid silent.

Delay and room are one shared bus, not one effect per part. Each part has
a send. The bus is a fixed 2048-sample buffer in the sampler. The callback
does not allocate it. Note repeat, probability, transpose, and humanize
run on the control thread before the note is queued.
