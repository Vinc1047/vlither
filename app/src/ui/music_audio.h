// The Music Rooms visualizer's levels, taken from the sound the music player really plays:
// a loopback of the player's web view processes alone (not the game, not other programs),
// turned into frequency bands. Windows 10 version 2004 and later; elsewhere there are none.
#ifndef UI_MUSIC_AUDIO_H
#define UI_MUSIC_AUDIO_H
#include <stdbool.h>

enum { MUSIC_AUDIO_BANDS = 38 };
// Asks for the levels of process `process` and those it started (0: none wanted). Cheap to call every
// frame; recording stops by itself a moment after nobody asks any more. Fills bands[MUSIC_AUDIO_BANDS]
// with 0..1, low to high frequencies, and returns true while sound is being read (silence is zeros).
bool music_audio_levels(unsigned process, float* bands);
void music_audio_shutdown(void);
#endif
