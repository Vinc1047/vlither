// Sound for the Kill Cam's clips, recorded while a game is on:
//   Game        what this game itself plays;
//   System      what the rest of the computer plays (music, voice chat), without the game;
//   Everything  both.
// Only what the computer plays is ever recorded: never a microphone.
// It is kept for the last minute or so, on the same clock the frames are
// stamped with, as 16-bit stereo. Windows only; elsewhere there is none.
#ifndef AUDIO_CAPTURE_H
#define AUDIO_CAPTURE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { AUDIO_OFF, AUDIO_GAME, AUDIO_SYSTEM, AUDIO_EVERYTHING, AUDIO_TARGETS };
// What is running: nothing, the target asked for, or less than it (said to the player).
enum { AUDIO_STATE_OFF, AUDIO_STATE_ON, AUDIO_STATE_FAILED, AUDIO_STATE_ALL_INSTEAD };

// The clock the sound is kept on, in seconds: the frames' own.
double audio_capture_clock(void);
// What to record from now on; AUDIO_OFF stops it. Cheap to call every frame.
void audio_capture_set(int target);
int audio_capture_state(void);
// Sample frames a second of what is kept; 0 while nothing is recorded.
int audio_capture_rate(void);
// The sound from `from` to `to` on the clock: malloc'ed 16-bit stereo, *frames
// sample frames of it, silent where nothing was recorded. NULL without sound.
int16_t* audio_capture_read(double from, double to, size_t* frames);
void audio_capture_shutdown(void);
#endif
