// Compressing every recorded frame is the Kill Cam's whole cost, so this file
// is optimised even in debug builds, where it would otherwise run three times slower.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O3")
#endif
#include "clip_writer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "../../../thermite/src/external/stb/stb_image_write.h"

typedef struct jpeg_output {
  uint8_t* data;
  size_t length, capacity;
  bool failed;
} jpeg_output;

static void jpeg_append(void* context, void* data, int size) {
  jpeg_output* out = context;
  if (out->failed || size <= 0) return;
  if (out->length + (size_t)size > out->capacity) {
    size_t capacity = out->capacity ? out->capacity * 2 : 65536;
    while (capacity < out->length + (size_t)size) capacity *= 2;
    uint8_t* grown = realloc(out->data, capacity);
    if (!grown) { out->failed = true; return; }
    out->data = grown;
    out->capacity = capacity;
  }
  memcpy(out->data + out->length, data, (size_t)size);
  out->length += (size_t)size;
}

uint8_t* clip_encode_jpeg(const uint8_t* rgba, int width, int height, int quality, size_t* length) {
  jpeg_output out = {0};
  if (!stbi_write_jpg_to_func(jpeg_append, &out, width, height, 4, rgba, quality) || out.failed || !out.length) {
    free(out.data);
    return NULL;
  }
  *length = out.length;
  return out.data;
}

static void put32(FILE* f, uint32_t v) {
  uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
  fwrite(b, 1, 4, f);
}
static void put16(FILE* f, uint16_t v) {
  uint8_t b[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
  fwrite(b, 1, 2, f);
}
static void tag(FILE* f, const char* name) { fwrite(name, 1, 4, f); }
// Fills in a chunk's size once its contents are written.
static void close_chunk(FILE* f, long size_at) {
  long end = ftell(f);
  fseek(f, size_at, SEEK_SET);
  put32(f, (uint32_t)(end - size_at - 4));
  fseek(f, end, SEEK_SET);
}

// Everything up to the first frame: the headers, then the start of the list of
// frames. Always the same length for a file with sound and for one without, so
// a recording written as it goes can come back and write them again once its
// numbers are known. audio_rate: 0 for a clip without sound; the sound is
// 16-bit stereo, audio_frames sample frames of it.
static void write_headers(FILE* f, double rate, size_t largest, size_t count, int width, int height, int audio_rate, uint64_t audio_frames, long* movie, long* movie_start) {
  tag(f, "RIFF"); put32(f, 0); tag(f, "AVI ");

  tag(f, "LIST"); long headers = ftell(f); put32(f, 0); tag(f, "hdrl");
  tag(f, "avih"); put32(f, 56);
  put32(f, (uint32_t)(1000000.0 / rate));           // microseconds per frame
  put32(f, (uint32_t)(largest * rate) + (uint32_t)audio_rate * CLIP_AUDIO_BLOCK); // peak bytes per second
  put32(f, 0);                                      // padding granularity
  put32(f, audio_rate ? 0x110 : 0x10);              // has an index; picture and sound are interleaved
  put32(f, (uint32_t)count);
  put32(f, 0);                                      // initial frames
  put32(f, audio_rate ? 2 : 1);                     // streams
  put32(f, (uint32_t)largest);                      // suggested buffer
  put32(f, (uint32_t)width); put32(f, (uint32_t)height);
  put32(f, 0); put32(f, 0); put32(f, 0); put32(f, 0);

  tag(f, "LIST"); long stream = ftell(f); put32(f, 0); tag(f, "strl");
  tag(f, "strh"); put32(f, 56);
  tag(f, "vids"); tag(f, "MJPG");
  put32(f, 0);                                      // flags
  put16(f, 0); put16(f, 0);                         // priority, language
  put32(f, 0);                                      // initial frames
  put32(f, 1000); put32(f, (uint32_t)(rate * 1000 + .5)); // scale, rate: frames per second = rate / scale
  put32(f, 0);                                      // start
  put32(f, (uint32_t)count);                        // length in frames
  put32(f, (uint32_t)largest);                      // suggested buffer
  put32(f, 0xffffffffu);                            // quality: default
  put32(f, 0);                                      // sample size: varies
  put16(f, 0); put16(f, 0); put16(f, (uint16_t)width); put16(f, (uint16_t)height);
  tag(f, "strf"); put32(f, 40);
  put32(f, 40); put32(f, (uint32_t)width); put32(f, (uint32_t)height);
  put16(f, 1); put16(f, 24);
  tag(f, "MJPG");
  put32(f, (uint32_t)width * (uint32_t)height * 3);
  put32(f, 0); put32(f, 0); put32(f, 0); put32(f, 0);
  close_chunk(f, stream);

  if (audio_rate) {
    tag(f, "LIST"); stream = ftell(f); put32(f, 0); tag(f, "strl");
    tag(f, "strh"); put32(f, 56);
    tag(f, "auds"); put32(f, 0);
    put32(f, 0);                                    // flags
    put16(f, 0); put16(f, 0);                       // priority, language
    put32(f, 0);                                    // initial frames
    put32(f, CLIP_AUDIO_BLOCK); put32(f, (uint32_t)audio_rate * CLIP_AUDIO_BLOCK); // scale, rate: sample frames per second
    put32(f, 0);                                    // start
    put32(f, (uint32_t)audio_frames);               // length in sample frames
    put32(f, (uint32_t)audio_rate * CLIP_AUDIO_BLOCK); // suggested buffer: a second
    put32(f, 0xffffffffu);                          // quality: default
    put32(f, CLIP_AUDIO_BLOCK);                     // sample size
    put16(f, 0); put16(f, 0); put16(f, 0); put16(f, 0);
    tag(f, "strf"); put32(f, 16);
    put16(f, 1); put16(f, 2);                       // PCM, stereo
    put32(f, (uint32_t)audio_rate); put32(f, (uint32_t)audio_rate * CLIP_AUDIO_BLOCK);
    put16(f, CLIP_AUDIO_BLOCK); put16(f, 16);       // bytes a sample frame, bits a sample
    close_chunk(f, stream);
  }
  close_chunk(f, headers);

  tag(f, "LIST"); *movie = ftell(f); put32(f, 0);
  *movie_start = ftell(f);
  tag(f, "movi");
}
// The rate a clip plays at. Captured frames are not evenly spaced (some are
// skipped under load), so it is their average and the clip keeps its real duration.
static double play_rate(size_t count, double duration) {
  double rate = count > 1 && duration > 0.001 ? (count - 1) / duration : 15;
  return rate < 1 ? 1 : rate > 120 ? 120 : rate;
}
static void write_frame(FILE* f, const uint8_t* data, size_t length) {
  tag(f, "00dc"); put32(f, (uint32_t)length);
  fwrite(data, 1, length, f);
  if (length & 1) fputc(0, f);                      // chunks start on even offsets
}
// A stretch of sound: sample frames of 16-bit stereo.
static void write_sound(FILE* f, const int16_t* samples, size_t frames) {
  tag(f, "01wb"); put32(f, (uint32_t)(frames * CLIP_AUDIO_BLOCK));
  fwrite(samples, CLIP_AUDIO_BLOCK, frames, f);
}

// What the index lists: every chunk of the file in its order, a picture or sound.
typedef struct chunk_list {
  uint32_t *offsets, *lengths;
  uint8_t* sound;  // 1 for a chunk of sound
  size_t count, capacity;
} chunk_list;
static bool chunk_add(chunk_list* list, uint32_t offset, uint32_t length, bool sound) {
  if (list->count == list->capacity) {
    size_t capacity = list->capacity ? list->capacity * 2 : 4096;
    uint32_t* offsets = realloc(list->offsets, capacity * sizeof(uint32_t));
    if (offsets) list->offsets = offsets;
    uint32_t* lengths = realloc(list->lengths, capacity * sizeof(uint32_t));
    if (lengths) list->lengths = lengths;
    uint8_t* kinds = realloc(list->sound, capacity);
    if (kinds) list->sound = kinds;
    if (!offsets || !lengths || !kinds) return false;
    list->capacity = capacity;
  }
  list->offsets[list->count] = offset;
  list->lengths[list->count] = length;
  list->sound[list->count++] = sound;
  return true;
}
static void chunk_free(chunk_list* list) {
  free(list->offsets);
  free(list->lengths);
  free(list->sound);
  memset(list, 0, sizeof(*list));
}
static void write_index(FILE* f, const chunk_list* list) {
  tag(f, "idx1"); put32(f, (uint32_t)(list->count * 16));
  for (size_t i = 0; i < list->count; i++) {
    tag(f, list->sound[i] ? "01wb" : "00dc"); put32(f, 0x10);  // every frame is a key frame
    put32(f, list->offsets[i]); put32(f, list->lengths[i]);
  }
}
// "vlmk": how many moments, then for each its time in milliseconds and its kind.
static void write_moments(FILE* f, const clip_moment* moments, size_t count) {
  if (!count) return;
  tag(f, "vlmk"); put32(f, (uint32_t)(4 + count * 8));
  put32(f, (uint32_t)count);
  for (size_t i = 0; i < count; i++) {
    put32(f, (uint32_t)(moments[i].seconds < 0 ? 0 : moments[i].seconds * 1000 + .5f));
    put32(f, (uint32_t)moments[i].kind);
  }
  // "vlnm": the victims' names, a moment each in the same order: a byte of length, then the name; padded to even.
  bool named = false;
  for (size_t i = 0; i < count; i++) named |= moments[i].name[0] != 0;
  if (!named) return;
  uint32_t size = 4;
  for (size_t i = 0; i < count; i++) size += 1 + (uint32_t)strnlen(moments[i].name, CLIP_MOMENT_NAME - 1);
  tag(f, "vlnm"); put32(f, size); put32(f, (uint32_t)count);
  for (size_t i = 0; i < count; i++) {
    uint8_t length = (uint8_t)strnlen(moments[i].name, CLIP_MOMENT_NAME - 1);
    fputc(length, f); fwrite(moments[i].name, 1, length, f);
  }
  if (size & 1) fputc(0, f);
}

bool clip_write_avi(const char* path, const clip_frame* frames, size_t count, int width, int height, const clip_moment* moments, size_t moment_count, const clip_audio* audio) {
  if (!count || width <= 0 || height <= 0) return false;
  if (audio && (audio->rate <= 0 || !audio->frames || !audio->samples)) audio = NULL;
  double rate = play_rate(count, frames[count - 1].time - frames[0].time);
  size_t largest = 0, total = audio ? audio->frames * CLIP_AUDIO_BLOCK : 0;
  for (size_t i = 0; i < count; i++) {
    if (frames[i].length > largest) largest = frames[i].length;
    total += frames[i].length;
  }
  // The index stores 32-bit offsets.
  if (total > 0x70000000u) return false;

  FILE* f = fopen(path, "wb");
  if (!f) return false;
  long movie, movie_start;
  write_headers(f, rate, largest, count, width, height, audio ? audio->rate : 0, audio ? audio->frames : 0, &movie, &movie_start);
  chunk_list chunks = {0};
  bool listed = true;
  size_t sound_at = 0;
  for (size_t i = 0; i < count && listed; i++) {
    listed = chunk_add(&chunks, (uint32_t)(ftell(f) - movie_start), (uint32_t)frames[i].length, false);
    write_frame(f, frames[i].data, frames[i].length);
    // After each picture, the sound up to the next one; after the last, the rest.
    if (audio && listed) {
      size_t until = i + 1 < count ? (size_t)((frames[i + 1].time - frames[0].time) * audio->rate) : audio->frames;
      if (until > audio->frames) until = audio->frames;
      if (until > sound_at) {
        listed = chunk_add(&chunks, (uint32_t)(ftell(f) - movie_start), (uint32_t)((until - sound_at) * CLIP_AUDIO_BLOCK), true);
        write_sound(f, audio->samples + sound_at * 2, until - sound_at);
        sound_at = until;
      }
    }
  }
  close_chunk(f, movie);
  write_index(f, &chunks);
  chunk_free(&chunks);
  write_moments(f, moments, moment_count);
  close_chunk(f, 4);
  bool ok = listed && !ferror(f);
  if (fclose(f) != 0) ok = false;
  if (!ok) remove(path);
  return ok;
}

// ---- a recording written as it goes ------------------------------------------
struct clip_stream {
  FILE* f;
  char path[260];
  int width, height, audio_rate;
  long movie, movie_start;
  chunk_list chunks;
  size_t count, largest, bytes;
  uint64_t audio_frames;
  double first, last;
  bool failed;
  // Moments as they came, on the frames' clock.
  struct { double time; int kind; char name[CLIP_MOMENT_NAME]; } moments[CLIP_MOMENTS];
  size_t moment_count;
};
// Short of what 32-bit offsets reach, with room for the largest frame and the index.
#define STREAM_LIMIT ((size_t)0x68000000u)

clip_stream* clip_stream_open(const char* path, int width, int height, int audio_rate) {
  if (width <= 0 || height <= 0) return NULL;
  clip_stream* s = calloc(1, sizeof(*s));
  if (!s) return NULL;
  s->f = fopen(path, "wb");
  if (!s->f) { free(s); return NULL; }
  snprintf(s->path, sizeof(s->path), "%s", path);
  s->width = width;
  s->height = height;
  s->audio_rate = audio_rate > 0 ? audio_rate : 0;
  write_headers(s->f, 30, 0, 0, width, height, s->audio_rate, 0, &s->movie, &s->movie_start);
  return s;
}
bool clip_stream_add(clip_stream* s, const uint8_t* jpeg, size_t length, double time) {
  if (s->failed || !length) return false;
  if (!chunk_add(&s->chunks, (uint32_t)(ftell(s->f) - s->movie_start), (uint32_t)length, false)) { s->failed = true; return false; }
  if (!s->count) s->first = time;
  s->last = time;
  s->count++;
  write_frame(s->f, jpeg, length);
  s->bytes += length + 8 + (length & 1);
  if (length > s->largest) s->largest = length;
  // A full disk shows here.
  if (ferror(s->f)) s->failed = true;
  return !s->failed;
}
bool clip_stream_audio(clip_stream* s, const int16_t* samples, size_t frames) {
  if (s->failed || !s->audio_rate || !frames) return !s->failed;
  if (!chunk_add(&s->chunks, (uint32_t)(ftell(s->f) - s->movie_start), (uint32_t)(frames * CLIP_AUDIO_BLOCK), true)) { s->failed = true; return false; }
  write_sound(s->f, samples, frames);
  s->audio_frames += frames;
  s->bytes += frames * CLIP_AUDIO_BLOCK + 8;
  if (ferror(s->f)) s->failed = true;
  return !s->failed;
}
void clip_stream_moment(clip_stream* s, int kind, double time, const char* name) {
  if (s->moment_count == CLIP_MOMENTS) return;
  s->moments[s->moment_count].time = time;
  snprintf(s->moments[s->moment_count].name, CLIP_MOMENT_NAME, "%s", name ? name : "");
  s->moments[s->moment_count++].kind = kind;
}
bool clip_stream_full(const clip_stream* s) { return s->failed || s->bytes + s->chunks.count * 16 >= STREAM_LIMIT; }
size_t clip_stream_frames(const clip_stream* s) { return s->count; }
bool clip_stream_close(clip_stream* s) {
  FILE* f = s->f;
  // Nothing worth keeping: less than two frames.
  bool ok = !ferror(f) && s->count >= 2;
  if (ok) {
    long movie_end = ftell(f);
    write_index(f, &s->chunks);
    // The moments that fall inside what was recorded, from its first frame.
    clip_moment moments[CLIP_MOMENTS];
    size_t moment_count = 0;
    for (size_t i = 0; i < s->moment_count; i++) {
      double seconds = s->moments[i].time - s->first;
      if (seconds < -.5 || seconds > s->last - s->first + .5) continue;
      if (seconds > s->last - s->first) seconds = s->last - s->first;
      moments[moment_count] = (clip_moment){seconds < 0 ? 0 : (float)seconds, s->moments[i].kind};
      memcpy(moments[moment_count++].name, s->moments[i].name, CLIP_MOMENT_NAME);
    }
    write_moments(f, moments, moment_count);
    long end = ftell(f);
    // The headers again, now that the rate and the frame count are known,
    // then the sizes they leave open: the file's and the list of frames'.
    long movie, movie_start;
    fseek(f, 0, SEEK_SET);
    write_headers(f, play_rate(s->count, s->last - s->first), s->largest, s->count, s->width, s->height, s->audio_rate, s->audio_frames, &movie, &movie_start);
    fseek(f, 4, SEEK_SET);
    put32(f, (uint32_t)(end - 8));
    fseek(f, s->movie, SEEK_SET);
    put32(f, (uint32_t)(movie_end - s->movie - 4));
    ok = !ferror(f);
  }
  if (fclose(f) != 0) ok = false;
  if (!ok) remove(s->path);
  chunk_free(&s->chunks);
  free(s);
  return ok;
}

static bool get32(FILE* f, uint32_t* v) {
  uint8_t b[4];
  if (fread(b, 1, 4, f) != 4) return false;
  *v = b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
  return true;
}
static bool get16(FILE* f, uint16_t* v) {
  uint8_t b[2];
  if (fread(b, 1, 2, f) != 2) return false;
  *v = (uint16_t)(b[0] | b[1] << 8);
  return true;
}

void clip_info_free(clip_info* info) {
  free(info->offsets);
  free(info->lengths);
  free(info->audio_offsets);
  free(info->audio_lengths);
  free(info->audio_starts);
  memset(info, 0, sizeof(*info));
}
// The stream headers inside the main list, which ends at `end`: the sound's rate when the
// clip has sound this game can play (16-bit stereo PCM, as it writes it).
// Whether a chunk of this size, starting at start, lies inside [start, end). Sizes come from the file:
// cast to a 32-bit long (Windows) a huge one turns negative and would seek backwards forever.
static bool chunk_fits(long start, uint32_t size, long end) {
  return start >= 0 && start <= end && (uint64_t)size + (size & 1) <= (uint64_t)(end - start);
}
static int read_audio_rate(FILE* f, long end) {
  char name[4], kind[4];
  uint32_t size;
  while (ftell(f) + 8 <= end && fread(name, 1, 4, f) == 4 && get32(f, &size)) {
    long start = ftell(f);
    if (!chunk_fits(start, size, end)) return 0;
    if (!memcmp(name, "LIST", 4) && fread(kind, 1, 4, f) == 4 && !memcmp(kind, "strl", 4)) {
      bool sound = false;
      uint32_t inner;
      while (ftell(f) + 8 <= start + (long)size && fread(name, 1, 4, f) == 4 && get32(f, &inner)) {
        long at = ftell(f);
        if (!chunk_fits(at, inner, start + (long)size)) return 0;
        if (!memcmp(name, "strh", 4) && fread(kind, 1, 4, f) == 4) sound = !memcmp(kind, "auds", 4);
        if (!memcmp(name, "strf", 4) && sound && inner >= 16) {
          uint16_t format, channels, align, bits;
          uint32_t rate, bytes;
          if (get16(f, &format) && get16(f, &channels) && get32(f, &rate) && get32(f, &bytes) && get16(f, &align) && get16(f, &bits) &&
              format == 1 && channels == 2 && bits == 16 && rate >= 8000 && rate <= 192000)
            return (int)rate;
        }
        if (fseek(f, at + (long)inner + (long)(inner & 1), SEEK_SET)) return 0;
      }
    }
    if (fseek(f, start + (long)size + (long)(size & 1), SEEK_SET)) return 0;
  }
  return 0;
}
bool clip_info_read(const char* path, clip_info* info) {
  memset(info, 0, sizeof(*info));
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  char name[4], kind[4];
  uint32_t size, value;
  long movie = -1;
  bool ok = false;
  if (fread(name, 1, 4, f) != 4 || memcmp(name, "RIFF", 4) || !get32(f, &size) || fread(kind, 1, 4, f) != 4 || memcmp(kind, "AVI ", 4)) goto done;
  if (fseek(f, 0, SEEK_END)) goto done;
  long file_end = ftell(f);
  if (file_end < 12 || fseek(f, 12, SEEK_SET)) goto done;
  while (fread(name, 1, 4, f) == 4 && get32(f, &size)) {
    long start = ftell(f);
    if (!chunk_fits(start, size, file_end)) break;
    if (!memcmp(name, "LIST", 4) && fread(kind, 1, 4, f) == 4) {
      if (!memcmp(kind, "movi", 4)) movie = start;
      // The headers start with the main one: microseconds a frame, ..., width and height.
      uint32_t header[10];
      if (!memcmp(kind, "hdrl", 4) && fread(name, 1, 4, f) == 4 && !memcmp(name, "avih", 4) && get32(f, &value) && value >= 40 && chunk_fits(ftell(f), value, start + (long)size)) {
        long main_header = ftell(f);
        for (int i = 0; i < 10; i++)
          if (!get32(f, &header[i])) goto done;
        info->rate = header[0] ? 1000000.0 / header[0] : 15;
        info->width = (int)header[8];
        info->height = (int)header[9];
        if (!fseek(f, main_header + (long)value + (long)(value & 1), SEEK_SET)) info->audio_rate = read_audio_rate(f, start + (long)size);
      }
    }
    if (!memcmp(name, "idx1", 4) && movie >= 0 && size >= 16 && !info->offsets) {
      uint32_t entries = size / 16, flags, offset, length;
      info->offsets = malloc(entries * sizeof(uint32_t));
      info->lengths = malloc(entries * sizeof(uint32_t));
      info->audio_offsets = malloc(entries * sizeof(uint32_t));
      info->audio_lengths = malloc(entries * sizeof(uint32_t));
      info->audio_starts = malloc(entries * sizeof(uint64_t));
      if (!info->offsets || !info->lengths || !info->audio_offsets || !info->audio_lengths || !info->audio_starts) goto done;
      for (uint32_t i = 0; i < entries; i++) {
        if (fread(kind, 1, 4, f) != 4 || !get32(f, &flags) || !get32(f, &offset) || !get32(f, &length)) goto done;
        // In the index they count from the list of frames, and point at the chunk's own header.
        offset += (uint32_t)movie + 8;
        if (kind[2] == 'w' && kind[3] == 'b') {
          if (!info->audio_rate) continue;
          info->audio_offsets[info->audio_chunks] = offset;
          info->audio_lengths[info->audio_chunks] = length;
          info->audio_starts[info->audio_chunks++] = info->audio_frames;
          info->audio_frames += length / CLIP_AUDIO_BLOCK;
        } else if (kind[2] == 'd') {
          info->offsets[info->count] = offset;
          info->lengths[info->count++] = length;
        }
      }
    }
    if(!memcmp(name,"vlct",4)&&size>=72){uint32_t version,flags;if(get32(f,&version)&&get32(f,&flags)&&version==1&&fread(info->context.server,1,64,f)==64){info->context.server[63]=0;info->context.known=true;info->context.battledome=(flags&1)!=0;}}
    if (!memcmp(name, "vlmk", 4) && size >= 4 && get32(f, &value)) {
      for (uint32_t i = 0; i < value && i < (size - 4) / 8 && info->moment_count < CLIP_MOMENTS; i++) {
        uint32_t milliseconds, moment;
        if (!get32(f, &milliseconds) || !get32(f, &moment)) break;
        info->moments[info->moment_count++] = (clip_moment){milliseconds / 1000.f, (int)moment};
      }
    }
    // The victims' names, after the moments (vlmk comes first).
    if (!memcmp(name, "vlnm", 4) && size >= 4 && get32(f, &value)) {
      for (uint32_t i = 0; i < value && i < (uint32_t)info->moment_count; i++) {
        int length = fgetc(f);
        if (length < 0) break;
        char text[256] = {0};
        if (length && fread(text, 1, (size_t)length, f) != (size_t)length) break;
        snprintf(info->moments[i].name, CLIP_MOMENT_NAME, "%s", text);
      }
    }
    if (fseek(f, start + (long)size + (long)(size & 1), SEEK_SET)) break;
  }
  ok = info->count >= 1 && info->width > 0 && info->height > 0 && info->width <= 8192 && info->height <= 8192 && info->rate > 0;
done:
  fclose(f);
  if (!ok) clip_info_free(info);
  return ok;
}
size_t clip_audio_read(FILE* f, const clip_info* info, uint64_t from, size_t frames, int16_t* out) {
  if (!info->audio_rate || from >= info->audio_frames) return 0;
  if (from + frames > info->audio_frames) frames = (size_t)(info->audio_frames - from);
  // The chunk the first sample frame is in, found by halving.
  uint32_t low = 0, high = info->audio_chunks;
  while (high - low > 1) {
    uint32_t middle = low + (high - low) / 2;
    if (info->audio_starts[middle] <= from) low = middle;
    else high = middle;
  }
  size_t done = 0;
  for (uint32_t chunk = low; chunk < info->audio_chunks && done < frames; chunk++) {
    uint64_t skip = from + done - info->audio_starts[chunk], have = info->audio_lengths[chunk] / CLIP_AUDIO_BLOCK;
    if (skip >= have) continue;
    size_t take = (size_t)(have - skip);
    if (take > frames - done) take = frames - done;
    if (fseek(f, (long)info->audio_offsets[chunk] + (long)(skip * CLIP_AUDIO_BLOCK), SEEK_SET) || fread(out + done * 2, CLIP_AUDIO_BLOCK, take, f) != take) break;
    done += take;
  }
  return done;
}

uint8_t* clip_read_frame(const char* path, double position, size_t* length) {
  clip_info info;
  if (!clip_info_read(path, &info)) return NULL;
  uint32_t pick = (uint32_t)(position * (info.count - 1) + .5);
  if (pick >= info.count) pick = info.count - 1;
  uint32_t bytes = info.lengths[pick];
  uint8_t* frame = NULL;
  FILE* f = bytes && bytes <= 64u * 1024 * 1024 ? fopen(path, "rb") : NULL;
  if (f) {
    frame = malloc(bytes);
    if (frame && (fseek(f, (long)info.offsets[pick], SEEK_SET) || fread(frame, 1, bytes, f) != bytes)) { free(frame); frame = NULL; }
    if (frame) *length = bytes;
    fclose(f);
  }
  clip_info_free(&info);
  return frame;
}

// A small optional RIFF chunk keeps the game's origin with copies and edits.
// Existing AVI players skip it. Reading context does not allocate frame indexes.
bool clip_context_read(const char* path,clip_context* context){
 memset(context,0,sizeof(*context));FILE* f=fopen(path,"rb");if(!f)return false;char kind[4];uint32_t size;
 if(fread(kind,1,4,f)!=4||memcmp(kind,"RIFF",4)||!get32(f,&size)||fread(kind,1,4,f)!=4||memcmp(kind,"AVI ",4)){fclose(f);return false;}
 if(fseek(f,0,SEEK_END)){fclose(f);return false;}long file_end=ftell(f);if(file_end<12||fseek(f,12,SEEK_SET)){fclose(f);return false;}
 while(fread(kind,1,4,f)==4&&get32(f,&size)){long start=ftell(f);if(start<0||start>file_end||(uint64_t)size+(size&1)>(uint64_t)(file_end-start))break;
  if(!memcmp(kind,"vlct",4)&&size>=72){uint32_t version,flags;if(get32(f,&version)&&get32(f,&flags)&&version==1&&fread(context->server,1,64,f)==64){context->server[63]=0;context->known=true;context->battledome=(flags&1)!=0;}}
  if(fseek(f,start+(long)size+(long)(size&1),SEEK_SET))break;
 }
 fclose(f);return context->known;
}
bool clip_context_write(const char* path,const clip_context* context){
 if(!context||!context->known)return true;FILE* f=fopen(path,"r+b");if(!f)return false;char head[4];uint32_t previous_size=0;
 bool ok=fread(head,1,4,f)==4&&!memcmp(head,"RIFF",4)&&get32(f,&previous_size)&&fread(head,1,4,f)==4&&!memcmp(head,"AVI ",4)&&fseek(f,0,SEEK_END)==0;long end=ftell(f);if(end<12||end>0x7fffffa0L)ok=false;
 if(!ok){fclose(f);return false;}
 char server[64]={0};snprintf(server,sizeof(server),"%s",context->server);ok=fwrite("vlct",1,4,f)==4;put32(f,72);put32(f,1);put32(f,context->battledome?1:0);ok=fwrite(server,1,64,f)==64&&ok&&!ferror(f);
 long last=ftell(f);if(ok&&last>=0&&!fseek(f,4,SEEK_SET)){put32(f,(uint32_t)last-8);ok=!ferror(f)&&fflush(f)==0;}else ok=false;
 if(!ok){clearerr(f);if(!fseek(f,4,SEEK_SET)){put32(f,previous_size);fflush(f);}
#ifdef _WIN32
  if(_chsize(_fileno(f),end)!=0)ok=false;
#else
  if(ftruncate(fileno(f),end)!=0)ok=false;
#endif
 }
 if(fclose(f))ok=false;return ok;
}
