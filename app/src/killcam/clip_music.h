// Music for the clip player: a sound file of the player's (MP3, WAV, M4A, WMA, FLAC: whatever Windows
// itself can read) taken into memory whole, as the 16-bit stereo sound clips are made of.
#ifndef CLIP_MUSIC_H
#define CLIP_MUSIC_H
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

// The longest music taken, in seconds; what comes after is left out.
#define CLIP_MUSIC_LONGEST (20 * 60)
// The file's sound at `rate` sample frames a second, two samples each. malloc'ed; NULL when the file
// cannot be read as sound (or anywhere but Windows). frames: how many sample frames there are.
int16_t* clip_music_load(const wchar_t* path, int rate, size_t* frames);
#endif
