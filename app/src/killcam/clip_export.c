#include "clip_export.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

// ---- GIF ------------------------------------------------------------------------------------------------
// A GIF holds 256 colours. They are the same for every frame here: 6 levels of red, 7 of green and 6 of
// blue (252 colours), reached with a fixed pattern of dots, so that a pixel that does not change from one
// frame to the next gets the same colour again. Such pixels are then left out of the frame (written as
// see-through over the frame before), which is what keeps the file small.
enum { GIF_TRANSPARENT = 255, GIF_WIDEST = 480, GIF_FASTEST = 15 };
typedef struct gif_out {
  FILE* f;
  int width, height;          // of the GIF's picture
  int every;                  // one frame in this many is kept
  int delay;                  // hundredths of a second a frame stays
  uint32_t seen;              // frames given so far
  uint8_t *now, *before, *sent;  // the frame in palette colours, the one before, and what is written
  bool any;
  // The bits of the frame being written, gathered into blocks of at most 255 bytes.
  uint8_t block[256];
  int block_length;
  uint32_t bits;
  int bit_count;
  // The strings of colours met so far in the frame being packed, and the code each got.
  int32_t keys[16384];
  uint16_t values[16384];
} gif_out;

static void gif_bits(gif_out* g, uint32_t code, int length) {
  g->bits |= code << g->bit_count;
  g->bit_count += length;
  while (g->bit_count >= 8) {
    g->block[g->block_length++] = (uint8_t)g->bits;
    g->bits >>= 8;
    g->bit_count -= 8;
    if (g->block_length == 255) {
      fputc(255, g->f);
      fwrite(g->block, 1, 255, g->f);
      g->block_length = 0;
    }
  }
}
// The picture's colour numbers, packed the way GIF packs them (LZW, codes of 9 to 12 bits).
static void gif_pack(gif_out* g, const uint8_t* pixels, size_t count) {
  enum { CLEAR = 256, END = 257, FIRST = 258, LIMIT = 4096, SLOTS = 16384 };
  int32_t* keys = g->keys;
  uint16_t* values = g->values;
  memset(keys, -1, sizeof(g->keys));
  int next = FIRST, length = 9;
  g->block_length = 0;
  g->bits = 0;
  g->bit_count = 0;
  fputc(8, g->f);
  gif_bits(g, CLEAR, length);
  int prefix = pixels[0];
  for (size_t i = 1; i < count; i++) {
    int c = pixels[i];
    int32_t key = prefix << 8 | c;
    uint32_t slot = ((uint32_t)key * 2654435761u) >> 18;
    while (keys[slot] != -1 && keys[slot] != key) slot = (slot + 1) & (SLOTS - 1);
    if (keys[slot] == key) {
      prefix = values[slot];
      continue;
    }
    gif_bits(g, (uint32_t)prefix, length);
    if (next < LIMIT) {
      keys[slot] = key;
      values[slot] = (uint16_t)next;
      // A code one bit longer is needed once the last one of this length was given out.
      if (next == 1 << length) length++;
      next++;
    } else {
      gif_bits(g, CLEAR, length);
      memset(keys, -1, sizeof(g->keys));
      next = FIRST;
      length = 9;
    }
    prefix = c;
  }
  gif_bits(g, (uint32_t)prefix, length);
  gif_bits(g, END, length);
  if (g->bit_count) gif_bits(g, 0, 8 - g->bit_count);
  if (g->block_length) {
    fputc(g->block_length, g->f);
    fwrite(g->block, 1, (size_t)g->block_length, g->f);
  }
  fputc(0, g->f);
}
static void gif_word(FILE* f, int value) {
  fputc(value & 255, f);
  fputc(value >> 8 & 255, f);
}
static gif_out* gif_open(const wchar_t* path, int width, int height, double rate) {
  gif_out* g = calloc(1, sizeof(*g));
  if (!g) return NULL;
  g->width = width > GIF_WIDEST ? GIF_WIDEST : width;
  g->height = (int)((double)height * g->width / width + .5);
  if (g->height < 1) g->height = 1;
  g->every = 1;
  while (rate / g->every > GIF_FASTEST + .5) g->every++;
  g->delay = (int)(100.0 * g->every / rate + .5);
  if (g->delay < 2) g->delay = 2;  // what browsers show as asked; shorter ones they slow down
  size_t pixels = (size_t)g->width * g->height;
  g->now = malloc(pixels);
  g->before = malloc(pixels);
  g->sent = malloc(pixels);
  g->f = g->now && g->before && g->sent ? _wfopen(path, L"wb") : NULL;
  if (!g->f) {
    free(g->now);
    free(g->before);
    free(g->sent);
    free(g);
    return NULL;
  }
  fwrite("GIF89a", 1, 6, g->f);
  gif_word(g->f, g->width);
  gif_word(g->f, g->height);
  fputc(0xf7, g->f);  // a table of 256 colours for all frames
  fputc(0, g->f);
  fputc(0, g->f);
  for (int i = 0; i < 256; i++) {
    int r = i / 42, green = i / 6 % 7, b = i % 6;
    if (i >= 252) r = green = b = 0;
    fputc(r * 255 / 5, g->f);
    fputc(green * 255 / 6, g->f);
    fputc(b * 255 / 5, g->f);
  }
  // Played over and over.
  fwrite("\x21\xff\x0bNETSCAPE2.0\x03\x01\x00\x00\x00", 1, 19, g->f);
  return g;
}
static bool gif_frame(gif_out* g, const uint8_t* rgba, int width, int height) {
  if (g->seen++ % (uint32_t)g->every) return true;
  // The dots: how much is added to a colour before it is cut down to its levels, by where the pixel is.
  static const uint8_t dots[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  size_t pixels = (size_t)g->width * g->height;
  for (int y = 0; y < g->height; y++) {
    // Each pixel is the middle of the part of the clip's picture it stands for, with its neighbour.
    int from_y = (int)(((int64_t)y * 2 + 1) * height / (g->height * 2));
    const uint8_t* line = rgba + (size_t)from_y * width * 4;
    for (int x = 0; x < g->width; x++) {
      int from_x = (int)(((int64_t)x * 2 + 1) * width / (g->width * 2));
      const uint8_t *p = line + (size_t)from_x * 4, *q = from_x + 1 < width ? p + 4 : p;
      int dot = dots[y & 3][x & 3];
      int r = (p[0] + q[0]) / 2, green = (p[1] + q[1]) / 2, b = (p[2] + q[2]) / 2;
      r = (r * 5 * 16 + dot * 255) / (255 * 16);
      green = (green * 6 * 16 + dot * 255) / (255 * 16);
      b = (b * 5 * 16 + dot * 255) / (255 * 16);
      g->now[(size_t)y * g->width + x] = (uint8_t)(r * 42 + green * 6 + b);
    }
  }
  for (size_t i = 0; i < pixels; i++) g->sent[i] = g->any && g->now[i] == g->before[i] ? GIF_TRANSPARENT : g->now[i];
  // How the frame is shown: left in place for the next, see-through where it is colour 255.
  fputc(0x21, g->f);
  fputc(0xf9, g->f);
  fputc(4, g->f);
  fputc(g->any ? 0x05 : 0x04, g->f);
  gif_word(g->f, g->delay);
  fputc(GIF_TRANSPARENT, g->f);
  fputc(0, g->f);
  fputc(0x2c, g->f);
  gif_word(g->f, 0);
  gif_word(g->f, 0);
  gif_word(g->f, g->width);
  gif_word(g->f, g->height);
  fputc(0, g->f);
  gif_pack(g, g->sent, pixels);
  uint8_t* swap = g->before;
  g->before = g->now;
  g->now = swap;
  g->any = true;
  return !ferror(g->f);
}
static bool gif_close(gif_out* g) {
  fputc(0x3b, g->f);
  bool ok = !ferror(g->f) && g->any;
  ok = fclose(g->f) == 0 && ok;
  free(g->now);
  free(g->before);
  free(g->sent);
  free(g);
  return ok;
}

// ---- MP4, by Media Foundation --------------------------------------------------------------------------
// Its libraries are asked for only here, when a clip is converted: a Windows without them (the N editions
// before the Media Feature Pack is put in) still runs the game, and only cannot convert to MP4.
typedef struct media_calls {
  HMODULE platform, readwrite;
  HRESULT(WINAPI* startup)(ULONG, DWORD);
  HRESULT(WINAPI* shutdown)(void);
  HRESULT(WINAPI* media_type)(IMFMediaType**);
  HRESULT(WINAPI* sample)(IMFSample**);
  HRESULT(WINAPI* buffer)(DWORD, IMFMediaBuffer**);
  HRESULT(WINAPI* attributes)(IMFAttributes**, UINT32);
  HRESULT(WINAPI* writer)(LPCWSTR, IMFByteStream*, IMFAttributes*, IMFSinkWriter**);
} media_calls;
typedef struct mp4_out {
  media_calls calls;
  bool com, started, begun;
  IMFSinkWriter* writer;
  DWORD video, audio;
  bool sound;
  int width, height, audio_rate;
  double rate;
  uint32_t bitrate;  // 0: about a tenth of a bit for each pixel of each frame
  uint64_t frames, sound_frames;
} mp4_out;

static bool media_load(media_calls* m) {
  m->platform = LoadLibraryA("mfplat.dll");
  m->readwrite = LoadLibraryA("mfreadwrite.dll");
  if (!m->platform || !m->readwrite) return false;
  m->startup = (void*)GetProcAddress(m->platform, "MFStartup");
  m->shutdown = (void*)GetProcAddress(m->platform, "MFShutdown");
  m->media_type = (void*)GetProcAddress(m->platform, "MFCreateMediaType");
  m->sample = (void*)GetProcAddress(m->platform, "MFCreateSample");
  m->buffer = (void*)GetProcAddress(m->platform, "MFCreateMemoryBuffer");
  m->attributes = (void*)GetProcAddress(m->platform, "MFCreateAttributes");
  m->writer = (void*)GetProcAddress(m->readwrite, "MFCreateSinkWriterFromURL");
  return m->startup && m->shutdown && m->media_type && m->sample && m->buffer && m->attributes && m->writer;
}
static void mp4_release(mp4_out* v) {
  if (v->writer) IMFSinkWriter_Release(v->writer);
  if (v->started) v->calls.shutdown();
  if (v->com) CoUninitialize();
  if (v->calls.readwrite) FreeLibrary(v->calls.readwrite);
  if (v->calls.platform) FreeLibrary(v->calls.platform);
  free(v);
}
static UINT64 pair(UINT32 high, UINT32 low) { return (UINT64)high << 32 | low; }
// The picture's two descriptions: what is written (H.264) and what is handed in (pixels as B, G, R, x).
static bool mp4_video(mp4_out* v) {
  UINT32 per_second = (UINT32)(v->rate * 1000 + .5);
  // About a tenth of a bit for each pixel of each frame: 12 Mbit/s at 1080p60, 2.8 at 720p30.
  double wanted = (double)v->width * v->height * v->rate * .1;
  UINT32 bitrate = (UINT32)(wanted < 800000 ? 800000 : wanted > 40000000 ? 40000000 : wanted);
  if (v->bitrate) bitrate = v->bitrate;
  bool ok = false;
  IMFMediaType *written = NULL, *given = NULL;
  if (SUCCEEDED(v->calls.media_type(&written)) && SUCCEEDED(v->calls.media_type(&given))) {
    IMFMediaType_SetGUID(written, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    IMFMediaType_SetGUID(written, &MF_MT_SUBTYPE, &MFVideoFormat_H264);
    IMFMediaType_SetUINT32(written, &MF_MT_AVG_BITRATE, bitrate);
    IMFMediaType_SetUINT32(written, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    IMFMediaType_SetUINT64(written, &MF_MT_FRAME_SIZE, pair((UINT32)v->width, (UINT32)v->height));
    IMFMediaType_SetUINT64(written, &MF_MT_FRAME_RATE, pair(per_second, 1000));
    IMFMediaType_SetUINT64(written, &MF_MT_PIXEL_ASPECT_RATIO, pair(1, 1));
    IMFMediaType_SetGUID(given, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    IMFMediaType_SetGUID(given, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
    IMFMediaType_SetUINT32(given, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    // Rows from the top down, as they are handed in.
    IMFMediaType_SetUINT32(given, &MF_MT_DEFAULT_STRIDE, (UINT32)(v->width * 4));
    IMFMediaType_SetUINT64(given, &MF_MT_FRAME_SIZE, pair((UINT32)v->width, (UINT32)v->height));
    IMFMediaType_SetUINT64(given, &MF_MT_FRAME_RATE, pair(per_second, 1000));
    IMFMediaType_SetUINT64(given, &MF_MT_PIXEL_ASPECT_RATIO, pair(1, 1));
    ok = SUCCEEDED(IMFSinkWriter_AddStream(v->writer, written, &v->video)) && SUCCEEDED(IMFSinkWriter_SetInputMediaType(v->writer, v->video, given, NULL));
  }
  if (written) IMFMediaType_Release(written);
  if (given) IMFMediaType_Release(given);
  return ok;
}
// The sound's: AAC written, the clip's own 16-bit stereo handed in. Without it the video is silent.
static bool mp4_audio(mp4_out* v) {
  bool ok = false;
  IMFMediaType *written = NULL, *given = NULL;
  if (SUCCEEDED(v->calls.media_type(&written)) && SUCCEEDED(v->calls.media_type(&given))) {
    IMFMediaType_SetGUID(written, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    IMFMediaType_SetGUID(written, &MF_MT_SUBTYPE, &MFAudioFormat_AAC);
    IMFMediaType_SetUINT32(written, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    IMFMediaType_SetUINT32(written, &MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32)v->audio_rate);
    IMFMediaType_SetUINT32(written, &MF_MT_AUDIO_NUM_CHANNELS, 2);
    IMFMediaType_SetUINT32(written, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 20000);  // 160 kbit/s
    IMFMediaType_SetGUID(given, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    IMFMediaType_SetGUID(given, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);
    IMFMediaType_SetUINT32(given, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    IMFMediaType_SetUINT32(given, &MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32)v->audio_rate);
    IMFMediaType_SetUINT32(given, &MF_MT_AUDIO_NUM_CHANNELS, 2);
    IMFMediaType_SetUINT32(given, &MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
    IMFMediaType_SetUINT32(given, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32)v->audio_rate * 4);
    IMFMediaType_SetUINT32(given, &MF_MT_ALL_SAMPLES_INDEPENDENT, 1);
    ok = SUCCEEDED(IMFSinkWriter_AddStream(v->writer, written, &v->audio)) && SUCCEEDED(IMFSinkWriter_SetInputMediaType(v->writer, v->audio, given, NULL));
  }
  if (written) IMFMediaType_Release(written);
  if (given) IMFMediaType_Release(given);
  return ok;
}
static mp4_out* mp4_open(const wchar_t* path, int width, int height, double rate, int audio_rate, uint32_t bitrate) {
  mp4_out* v = calloc(1, sizeof(*v));
  if (!v) return NULL;
  // H.264 takes even sizes only: an odd last column or row is left out.
  v->width = width & ~1;
  v->height = height & ~1;
  v->rate = rate;
  v->audio_rate = audio_rate;
  v->bitrate = bitrate;
  HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
  v->com = SUCCEEDED(com);
  bool ok = v->width >= 16 && v->height >= 16 && rate > 0 && (v->com || com == RPC_E_CHANGED_MODE) && media_load(&v->calls);
  if (ok) ok = v->started = SUCCEEDED(v->calls.startup(MF_VERSION, MFSTARTUP_LITE));
  if (ok) {
    // The graphics card's own encoder where there is one: far quicker, and the same file.
    IMFAttributes* wishes = NULL;
    if (SUCCEEDED(v->calls.attributes(&wishes, 1))) IMFAttributes_SetUINT32(wishes, &MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, 1);
    ok = SUCCEEDED(v->calls.writer(path, NULL, wishes, &v->writer));
    if (wishes) IMFAttributes_Release(wishes);
  }
  if (ok) ok = mp4_video(v);
  if (ok && (audio_rate == 44100 || audio_rate == 48000)) v->sound = mp4_audio(v);
  if (ok) ok = v->begun = SUCCEEDED(IMFSinkWriter_BeginWriting(v->writer));
  if (!ok) {
    mp4_release(v);
    DeleteFileW(path);
    return NULL;
  }
  return v;
}
// One piece handed to the writer: `length` bytes, shown from `time` for `duration` (both in 100
// nanoseconds). A picture's pixels are put in the writer's order on the way; sound is copied as it is.
static bool mp4_give(mp4_out* v, DWORD stream, DWORD length, LONGLONG time, LONGLONG duration, const void* source, bool picture, int source_width) {
  IMFMediaBuffer* buffer = NULL;
  IMFSample* sample = NULL;
  BYTE* data = NULL;
  bool ok = SUCCEEDED(v->calls.buffer(length, &buffer)) && SUCCEEDED(IMFMediaBuffer_Lock(buffer, &data, NULL, NULL));
  if (ok) {
    if (picture) {
      // R, G, B, A in; B, G, R, x out.
      for (int y = 0; y < v->height; y++) {
        const uint8_t* from = (const uint8_t*)source + (size_t)y * source_width * 4;
        uint8_t* to = data + (size_t)y * v->width * 4;
        for (int x = 0; x < v->width; x++, from += 4, to += 4) {
          to[0] = from[2];
          to[1] = from[1];
          to[2] = from[0];
          to[3] = 255;
        }
      }
    } else memcpy(data, source, length);
    IMFMediaBuffer_Unlock(buffer);
    ok = SUCCEEDED(IMFMediaBuffer_SetCurrentLength(buffer, length)) && SUCCEEDED(v->calls.sample(&sample)) && SUCCEEDED(IMFSample_AddBuffer(sample, buffer)) &&
         SUCCEEDED(IMFSample_SetSampleTime(sample, time)) && SUCCEEDED(IMFSample_SetSampleDuration(sample, duration)) &&
         SUCCEEDED(IMFSinkWriter_WriteSample(v->writer, stream, sample));
  }
  if (sample) IMFSample_Release(sample);
  if (buffer) IMFMediaBuffer_Release(buffer);
  return ok;
}

// ---- either ---------------------------------------------------------------------------------------------
struct clip_export {
  int format, width, height;
  wchar_t path[1024];
  gif_out* gif;
  mp4_out* mp4;
};
static clip_export* export_open(const wchar_t* path, int format, int width, int height, double rate, int audio_rate, uint32_t bitrate) {
  if (!path || width < 1 || height < 1 || !(rate > 0) || wcslen(path) >= 1024) return NULL;
  clip_export* out = calloc(1, sizeof(*out));
  if (!out) return NULL;
  out->format = format;
  out->width = width;
  out->height = height;
  wcscpy(out->path, path);
  if (format == CLIP_EXPORT_GIF) out->gif = gif_open(path, width, height, rate);
  else out->mp4 = mp4_open(path, width, height, rate, audio_rate, bitrate);
  if (!out->gif && !out->mp4) {
    free(out);
    return NULL;
  }
  return out;
}
clip_export* clip_export_open(const wchar_t* path, int format, int width, int height, double rate, int audio_rate) {
  return export_open(path, format, width, height, rate, audio_rate, 0);
}
clip_export* clip_export_open_mp4(const wchar_t* path, int width, int height, double rate, int audio_rate, uint32_t bitrate) {
  return export_open(path, CLIP_EXPORT_MP4, width, height, rate, audio_rate, bitrate);
}
bool clip_export_frame(clip_export* out, const uint8_t* rgba) {
  if (out->gif) return gif_frame(out->gif, rgba, out->width, out->height);
  mp4_out* v = out->mp4;
  LONGLONG from = (LONGLONG)(v->frames * 1e7 / v->rate), until = (LONGLONG)((v->frames + 1) * 1e7 / v->rate);
  v->frames++;
  return mp4_give(v, v->video, (DWORD)(v->width * v->height * 4), from, until - from, rgba, true, out->width);
}
bool clip_export_audio(clip_export* out, const int16_t* samples, size_t frames) {
  mp4_out* v = out->mp4;
  if (!v || !v->sound || !frames) return true;
  LONGLONG from = (LONGLONG)(v->sound_frames * 1e7 / v->audio_rate), until = (LONGLONG)((v->sound_frames + frames) * 1e7 / v->audio_rate);
  v->sound_frames += frames;
  return mp4_give(v, v->audio, (DWORD)(frames * 4), from, until - from, samples, false, 0);
}
bool clip_export_close(clip_export* out, bool keep) {
  bool ok = keep;
  if (out->gif) ok = gif_close(out->gif) && ok;
  if (out->mp4) {
    // Finishing writes the file's index; a file given up is not finished, only let go of.
    if (keep) ok = out->mp4->frames > 0 && SUCCEEDED(IMFSinkWriter_Finalize(out->mp4->writer));
    mp4_release(out->mp4);
  }
  if (!ok) DeleteFileW(out->path);
  free(out);
  return ok;
}
#else
// The converters are Windows' own; elsewhere there are none.
clip_export* clip_export_open(const wchar_t* path, int format, int width, int height, double rate, int audio_rate) {
  (void)path; (void)format; (void)width; (void)height; (void)rate; (void)audio_rate;
  return NULL;
}
clip_export* clip_export_open_mp4(const wchar_t* path, int width, int height, double rate, int audio_rate, uint32_t bitrate) {
  (void)path; (void)width; (void)height; (void)rate; (void)audio_rate; (void)bitrate;
  return NULL;
}
bool clip_export_frame(clip_export* out, const uint8_t* rgba) { (void)out; (void)rgba; return false; }
bool clip_export_audio(clip_export* out, const int16_t* samples, size_t frames) { (void)out; (void)samples; (void)frames; return false; }
bool clip_export_close(clip_export* out, bool keep) { (void)out; (void)keep; return false; }
#endif
