// A clip written out in another format than the game's own, for use outside the game: MP4 (H.264 video
// and AAC sound, made by the encoders Windows carries) or an animated GIF (no sound, a smaller picture,
// fewer frames). Nothing here touches the game or the GPU; it is driven from the clip player's saving thread.
#ifndef CLIP_EXPORT_H
#define CLIP_EXPORT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

enum { CLIP_EXPORT_MP4, CLIP_EXPORT_GIF };
typedef struct clip_export clip_export;

// path: the file to write. rate: frames a second. audio_rate: 0 for none (a GIF never has any; MP4 takes
// 44100 and 48000, and is written silent for any other). NULL when it cannot be made: on Windows without
// its media parts, or anywhere but Windows.
clip_export* clip_export_open(const wchar_t* path, int format, int width, int height, double rate, int audio_rate);
// An MP4 at bitrate bits a second (the Clip Repository's uploads; clip_upload.c then moves its index to the front).
clip_export* clip_export_open_mp4(const wchar_t* path, int width, int height, double rate, int audio_rate, uint32_t bitrate);
// The next frame: width x height RGBA pixels, top row first.
bool clip_export_frame(clip_export* out, const uint8_t* rgba);
// The sound that follows what was added so far: 16-bit stereo sample frames.
bool clip_export_audio(clip_export* out, const int16_t* samples, size_t frames);
// Finishes the file. keep false (or a failure): no file is left. False when it failed.
bool clip_export_close(clip_export* out, bool keep);
#endif
