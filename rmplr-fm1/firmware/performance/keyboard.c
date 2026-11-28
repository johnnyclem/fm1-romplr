#include "keyboard.h"

#include "../platform/platform.h"

int rmplr_key_note(int key, int octave) {
    int note;
    if (key < 0 || key >= RMPLR_KEY_COUNT) return -1;
    note = RMPLR_KEY_BASE + octave * 12 + key;
    if (note < 0 || note > 127) return -1;
    return note;
}
