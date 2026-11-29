// Kill Cam clips on disk: frames compressed as JPEG, stored one after the
// other in an AVI file (Motion JPEG), which Windows and every common player
// open without extra codecs. Nothing here touches the game or the GPU.
#ifndef CLIP_WRITER_H
#define CLIP_WRITER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct clip_frame {
  double time;     // seconds, on any clock that only moves forward
  uint8_t* data;   // one JPEG image
  size_t length;
} clip_frame;

// A moment of a clip that the player marks on its timeline: a kill, or the
// player's death. seconds: from the clip's first frame.
enum { CLIP_MOMENT_KILL = 1, CLIP_MOMENT_DEATH = 2 };
#define CLIP_MOMENTS 256
// name: a kill's victim, the snake name seen dying there ("" when it could not be told).
#define CLIP_MOMENT_NAME 40
typedef struct clip_moment {
  float seconds;
  int kind;
  char name[CLIP_MOMENT_NAME];
} clip_moment;

// The sound of a clip: 16-bit stereo PCM, `frames` sample frames (two samples
// each) at `rate` a second, from the clip's first frame on.
#define CLIP_AUDIO_BLOCK 4  // bytes a sample frame
typedef struct clip_audio {
  int rate;
  const int16_t* samples;
  size_t frames;
} clip_audio;

// Compresses width x height RGBA pixels (top row first). The result is
// malloc'ed; NULL when it fails.
uint8_t* clip_encode_jpeg(const uint8_t* rgba, int width, int height, int quality, size_t* length);
// Writes the frames as one clip, played at the rate they were captured at.
// The moments go into a chunk of their own after the index, which other players skip.
// audio: NULL for a clip without sound.
bool clip_write_avi(const char* path, const clip_frame* frames, size_t count, int width, int height, const clip_moment* moments, size_t moment_count, const clip_audio* audio);
// A recording of any length, written to disk frame by frame as it is made.
// time: seconds on a clock that only moves forward, without the pauses.
typedef struct clip_stream clip_stream;
// audio_rate: 0 for a recording without sound.
clip_stream* clip_stream_open(const char* path, int width, int height, int audio_rate);
bool clip_stream_add(clip_stream* stream, const uint8_t* jpeg, size_t length, double time);
// The sound that follows what was added so far, in the order it plays.
bool clip_stream_audio(clip_stream* stream, const int16_t* samples, size_t frames);
// A moment, on the clock the frames are given on.
void clip_stream_moment(clip_stream* stream, int kind, double time, const char* name);
// The file has reached the size one AVI can hold (or writing failed): close it.
bool clip_stream_full(const clip_stream* stream);
size_t clip_stream_frames(const clip_stream* stream);
// Finishes the file; false (and no file) when it failed or held under two frames.
bool clip_stream_close(clip_stream* stream);
// One frame of a clip as its JPEG image: position 0 is the first, 1 the last.
// malloc'ed; NULL when the file is not a clip or cannot be read.
uint8_t* clip_read_frame(const char* path, double position, size_t* length);

// A clip opened for playing: where each frame's JPEG lies in the file, the rate
// they play at and the moments marked in it.
typedef struct clip_context { bool known,battledome;char server[64]; } clip_context;
bool clip_context_read(const char* path,clip_context* context);
bool clip_context_write(const char* path,const clip_context* context);
typedef struct clip_info {
 clip_context context;
  int width, height;
  double rate;           // frames per second
  uint32_t count;        // frames
  uint32_t *offsets, *lengths;  // of each frame's JPEG, from the start of the file
  clip_moment moments[CLIP_MOMENTS];
  int moment_count;
  // The sound, when the clip has any (audio_rate 0: none): its chunks in the file, and the
  // sample frame each starts at.
  int audio_rate;
  uint32_t audio_chunks;
  uint32_t *audio_offsets, *audio_lengths;
  uint64_t* audio_starts;
  uint64_t audio_frames;
} clip_info;
// False when the file is not a clip. clip_info_free releases what it holds.
bool clip_info_read(const char* path, clip_info* info);
void clip_info_free(clip_info* info);
// Reads `frames` sample frames of the clip's sound from sample frame `from` on,
// out of its open file. Returns how many it got (fewer at the end).
size_t clip_audio_read(FILE* f, const clip_info* info, uint64_t from, size_t frames, int16_t* out);
#endif
