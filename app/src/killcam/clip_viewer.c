#include "clip_viewer.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../rendering/animated_background.h"

#ifdef _WIN32
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <mmsystem.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

#define LONGEST 1280  // the picture's longer side at most, on the texture

struct clip_viewer {
  wchar_t path[600];
  HANDLE thread;
  CRITICAL_SECTION lock;
  volatile LONG stop, state;  // state: 0 opening, 1 ready, -1 failed
  // The picture, as the thread hands it over: its size on the texture, the newest frame and a count of frames given.
  int w, h;
  uint8_t* latest;
  volatile LONG latest_seq;
  LONG shown_seq;
  animated_background* tex_holder;
  texture* tex;
  // The clock: playing, or not; where it was at `since` (a QueryPerformanceCounter time); a seek asked for.
  double duration, base, since, seek_to;
  bool playing, ended, seek_asked, scrubbing, was_playing;
  // The sound, whole: 16-bit stereo at `rate`.
  int16_t* sound;
  size_t sound_frames;
  int rate;
  HWAVEOUT out;
  WAVEHDR header;
  float volume;
  bool muted;  // a preview: no sound decoded or played
};

static struct {
  bool tried, ok;
  HRESULT(WINAPI* startup)(ULONG, DWORD);
  HRESULT(WINAPI* shutdown)(void);
  HRESULT(WINAPI* attributes)(IMFAttributes**, UINT32);
  HRESULT(WINAPI* media_type)(IMFMediaType**);
  HRESULT(WINAPI* reader)(LPCWSTR, IMFAttributes*, IMFSourceReader**);
} mf;
static bool mf_load(void) {
  if (mf.tried) return mf.ok;
  mf.tried = true;
  HMODULE platform = LoadLibraryA("mfplat.dll"), readwrite = LoadLibraryA("mfreadwrite.dll");
  if (!platform || !readwrite) return false;
  mf.startup = (void*)GetProcAddress(platform, "MFStartup");
  mf.shutdown = (void*)GetProcAddress(platform, "MFShutdown");
  mf.attributes = (void*)GetProcAddress(platform, "MFCreateAttributes");
  mf.media_type = (void*)GetProcAddress(platform, "MFCreateMediaType");
  mf.reader = (void*)GetProcAddress(readwrite, "MFCreateSourceReaderFromURL");
  mf.ok = mf.startup && mf.shutdown && mf.attributes && mf.media_type && mf.reader;
  return mf.ok;
}
static double now_seconds(void) {
  LARGE_INTEGER count, rate;
  QueryPerformanceCounter(&count);
  QueryPerformanceFrequency(&rate);
  return (double)count.QuadPart / rate.QuadPart;
}
static double clock_at(const clip_viewer* v) {
  double at = v->playing ? v->base + (now_seconds() - v->since) : v->base;
  return at > v->duration ? v->duration : at;
}

// The sound from `from` seconds on, handed to the sound card (anything playing stops first).
static void sound_from(clip_viewer* v, double from) {
  if (!v->out) return;
  waveOutReset(v->out);
  if (v->header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(v->out, &v->header, sizeof(v->header));
  memset(&v->header, 0, sizeof(v->header));
  size_t first = (size_t)(from * v->rate);
  if (!v->playing || first >= v->sound_frames) return;
  v->header.lpData = (LPSTR)(v->sound + first * 2);
  v->header.dwBufferLength = (DWORD)((v->sound_frames - first) * 4);
  if (waveOutPrepareHeader(v->out, &v->header, sizeof(v->header)) == MMSYSERR_NOERROR) waveOutWrite(v->out, &v->header, sizeof(v->header));
}

// The sound decoded whole, as 16-bit stereo. A clip without sound (or one Windows cannot decode) plays silent.
static void decode_sound(clip_viewer* v) {
  IMFSourceReader* reader = NULL;
  IMFMediaType *wanted = NULL, *given = NULL;
  if (FAILED(mf.reader(v->path, NULL, &reader))) return;
  IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
  bool ok = SUCCEEDED(IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE)) && SUCCEEDED(mf.media_type(&wanted));
  if (ok) {
    IMFMediaType_SetGUID(wanted, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    IMFMediaType_SetGUID(wanted, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);
    IMFMediaType_SetUINT32(wanted, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    ok = SUCCEEDED(IMFSourceReader_SetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, NULL, wanted)) &&
         SUCCEEDED(IMFSourceReader_GetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &given));
  }
  UINT32 channels = 0, rate = 0, bits = 0;
  if (ok) {
    IMFMediaType_GetUINT32(given, &MF_MT_AUDIO_NUM_CHANNELS, &channels);
    IMFMediaType_GetUINT32(given, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
    IMFMediaType_GetUINT32(given, &MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
    ok = (channels == 1 || channels == 2) && rate >= 8000 && rate <= 192000 && bits == 16;
  }
  size_t room = ok ? (size_t)(fmin(v->duration, 61) + 1) * rate : 0, frames = 0;
  int16_t* sound = room ? malloc(room * 4) : NULL;
  while (sound && !v->stop) {
    DWORD index = 0, flags = 0;
    LONGLONG at = 0;
    IMFSample* sample = NULL;
    if (FAILED(IMFSourceReader_ReadSample(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, &index, &flags, &at, &sample)) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
      if (sample) IMFSample_Release(sample);
      break;
    }
    if (!sample) continue;
    IMFMediaBuffer* buffer = NULL;
    BYTE* data = NULL;
    DWORD length = 0;
    if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(sample, &buffer)) && SUCCEEDED(IMFMediaBuffer_Lock(buffer, &data, NULL, &length))) {
      size_t count = length / (2 * channels);
      for (size_t i = 0; i < count && frames < room; i++, frames++) {
        const int16_t* p = (const int16_t*)data + i * channels;
        sound[frames * 2] = p[0];
        sound[frames * 2 + 1] = channels == 2 ? p[1] : p[0];
      }
      IMFMediaBuffer_Unlock(buffer);
    }
    if (buffer) IMFMediaBuffer_Release(buffer);
    IMFSample_Release(sample);
  }
  if (given) IMFMediaType_Release(given);
  if (wanted) IMFMediaType_Release(wanted);
  IMFSourceReader_Release(reader);
  if (!frames) { free(sound); return; }
  WAVEFORMATEX format = {.wFormatTag = WAVE_FORMAT_PCM, .nChannels = 2, .nSamplesPerSec = rate, .wBitsPerSample = 16, .nBlockAlign = 4, .nAvgBytesPerSec = rate * 4};
  EnterCriticalSection(&v->lock);
  v->sound = sound, v->sound_frames = frames, v->rate = (int)rate;
  if (waveOutOpen(&v->out, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) v->out = NULL;
  if (v->out) {
    DWORD level = (DWORD)(v->volume * 0xffff);
    waveOutSetVolume(v->out, level | level << 16);
  }
  LeaveCriticalSection(&v->lock);
}

// IID_IMF2DBuffer, here so that no GUID library is needed.
static const GUID iid_2d_buffer = {0x7dc9d5f9, 0x9ed9, 0x44ec, {0x9b, 0xbf, 0x06, 0x00, 0xbb, 0x58, 0x9f, 0xbb}};
// The picture of a decoded sample onto `frame` (the texture's size), as R, G, B, A. Its rows are as far apart as the
// decoder put them: a 2D buffer says so itself (a clip whose width is no multiple of 16, a cropped edit, has rows
// longer than its picture); a plain one, from its length when that leaves room for longer rows than the type says.
static void take_picture(clip_viewer* v, IMFSample* sample, int w, int h, LONG stride, uint8_t* frame) {
  IMFMediaBuffer* buffer = NULL;
  BYTE* data = NULL;
  DWORD length = 0;
  if (SUCCEEDED(IMFSample_GetBufferByIndex(sample, 0, &buffer))) {
    IMF2DBuffer* flat = NULL;
    if (SUCCEEDED(IMFMediaBuffer_QueryInterface(buffer, &iid_2d_buffer, (void**)&flat))) {
      BYTE* first = NULL;
      LONG pitch = 0;
      if (SUCCEEDED(IMF2DBuffer_Lock2D(flat, &first, &pitch))) {
        if (pitch != 0 && (pitch < 0 ? -pitch : pitch) >= w * 4)
          for (int y = 0; y < v->h; y++) {
            // A negative pitch is a picture stored bottom up: first is its top row all the same.
            const BYTE* row = first + (ptrdiff_t)(y * h / v->h) * pitch;
            uint8_t* out = frame + (size_t)y * v->w * 4;
            for (int x = 0; x < v->w; x++) {
              const BYTE* p = row + (size_t)(x * w / v->w) * 4;
              out[x * 4] = p[2], out[x * 4 + 1] = p[1], out[x * 4 + 2] = p[0], out[x * 4 + 3] = 255;
            }
          }
        IMF2DBuffer_Unlock2D(flat);
        IMF2DBuffer_Release(flat);
        IMFMediaBuffer_Release(buffer);
        return;
      }
      IMF2DBuffer_Release(flat);
    }
    IMFMediaBuffer_Release(buffer);
    buffer = NULL;
  }
  if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(sample, &buffer)) && SUCCEEDED(IMFMediaBuffer_Lock(buffer, &data, NULL, &length))) {
    LONG pitch = stride < 0 ? -stride : stride;
    if (pitch < w * 4) pitch = w * 4;
    if (h > 0 && length / (DWORD)h > (DWORD)pitch && length % (DWORD)h == 0) pitch = (LONG)(length / (DWORD)h);
    if ((DWORD)pitch * h <= length)
      for (int y = 0; y < v->h; y++) {
        int source_y = y * h / v->h;
        const BYTE* row = data + (size_t)(stride < 0 ? h - 1 - source_y : source_y) * pitch;
        uint8_t* out = frame + (size_t)y * v->w * 4;
        for (int x = 0; x < v->w; x++) {
          const BYTE* p = row + (size_t)(x * w / v->w) * 4;
          out[x * 4] = p[2], out[x * 4 + 1] = p[1], out[x * 4 + 2] = p[0], out[x * 4 + 3] = 255;
        }
      }
    IMFMediaBuffer_Unlock(buffer);
  }
  if (buffer) IMFMediaBuffer_Release(buffer);
}
// The decoder changed its output (its size or its rows, after the first frames of some clips): read it again.
static void type_changed(IMFSourceReader* reader, DWORD flags, int* w, int* h, LONG* stride) {
  if (!(flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) return;
  IMFMediaType* given = NULL;
  if (FAILED(IMFSourceReader_GetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &given))) return;
  UINT64 size = 0;
  UINT32 raw = 0;
  if (SUCCEEDED(IMFMediaType_GetUINT64(given, &MF_MT_FRAME_SIZE, &size)) && (int)(size >> 32) > 0 && (int)(size & 0xffffffff) > 0) {
    *w = (int)(size >> 32), *h = (int)(size & 0xffffffff);
    *stride = SUCCEEDED(IMFMediaType_GetUINT32(given, &MF_MT_DEFAULT_STRIDE, &raw)) ? (LONG)(INT32)raw : *w * 4;
  }
  IMFMediaType_Release(given);
}
static void hand_over(clip_viewer* v, const uint8_t* frame) {
  EnterCriticalSection(&v->lock);
  memcpy(v->latest, frame, (size_t)v->w * v->h * 4);
  LeaveCriticalSection(&v->lock);
  InterlockedIncrement(&v->latest_seq);
}

static DWORD WINAPI viewer_thread(void* argument) {
  clip_viewer* v = argument;
  bool com = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED)), started = SUCCEEDED(mf.startup(MF_VERSION, MFSTARTUP_LITE));
  IMFSourceReader* reader = NULL;
  IMFAttributes* attributes = NULL;
  IMFMediaType *wanted = NULL, *given = NULL;
  int w = 0, h = 0;
  LONG stride = 0;
  bool ok = started && SUCCEEDED(mf.attributes(&attributes, 1));
  if (ok) IMFAttributes_SetUINT32(attributes, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
  ok = ok && SUCCEEDED(mf.reader(v->path, attributes, &reader));
  if (ok) {
    IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    ok = SUCCEEDED(mf.media_type(&wanted));
  }
  if (ok) {
    IMFMediaType_SetGUID(wanted, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    IMFMediaType_SetGUID(wanted, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
    ok = SUCCEEDED(IMFSourceReader_SetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, wanted)) &&
         SUCCEEDED(IMFSourceReader_GetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &given));
  }
  UINT64 size = 0;
  if (ok) ok = SUCCEEDED(IMFMediaType_GetUINT64(given, &MF_MT_FRAME_SIZE, &size));
  if (ok) {
    w = (int)(size >> 32), h = (int)(size & 0xffffffff);
    UINT32 raw = 0;
    stride = SUCCEEDED(IMFMediaType_GetUINT32(given, &MF_MT_DEFAULT_STRIDE, &raw)) ? (LONG)(INT32)raw : w * 4;
    ok = w > 0 && h > 0 && w <= 8192 && h <= 8192;
  }
  if (ok) {
    PROPVARIANT length;
    PropVariantInit(&length);
    if (SUCCEEDED(IMFSourceReader_GetPresentationAttribute(reader, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &length))) v->duration = length.uhVal.QuadPart / 1e7;
    PropVariantClear(&length);
    float scale = fminf(1, (float)LONGEST / (w > h ? w : h));
    v->w = (int)fmaxf(1, roundf(w * scale)), v->h = (int)fmaxf(1, roundf(h * scale));
    v->latest = malloc((size_t)v->w * v->h * 4);
    ok = v->latest && v->duration > 0;
  }
  uint8_t* frame = ok ? malloc((size_t)v->w * v->h * 4) : NULL;
  ok = ok && frame;
  if (ok && !v->muted) decode_sound(v);
  // The first frame, then ready: it starts playing.
  bool have_first = false;
  while (ok && !v->stop && !have_first) {
    DWORD index = 0, flags = 0;
    LONGLONG at = 0;
    IMFSample* sample = NULL;
    if (FAILED(IMFSourceReader_ReadSample(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &index, &flags, &at, &sample)) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) { ok = false; break; }
    type_changed(reader, flags, &w, &h, &stride);
    if (!sample) continue;
    take_picture(v, sample, w, h, stride, frame);
    IMFSample_Release(sample);
    hand_over(v, frame);
    have_first = true;
  }
  if (ok) {
    EnterCriticalSection(&v->lock);
    v->playing = true, v->base = 0, v->since = now_seconds();
    sound_from(v, 0);
    LeaveCriticalSection(&v->lock);
  }
  InterlockedExchange(&v->state, ok ? 1 : -1);
  // Frames in turn, each handed over when the clock reaches it; a seek starts again from the frame before the time asked.
  LONGLONG next_time = -1;
  IMFSample* waiting = NULL;
  while (ok && !v->stop) {
    EnterCriticalSection(&v->lock);
    bool seek = v->seek_asked, playing = v->playing;
    double seek_to = v->seek_to, now = clock_at(v);
    v->seek_asked = false;
    LeaveCriticalSection(&v->lock);
    if (seek) {
      if (waiting) { IMFSample_Release(waiting); waiting = NULL; }
      PROPVARIANT at;
      PropVariantInit(&at);
      at.vt = VT_I8;
      at.hVal.QuadPart = (LONGLONG)(seek_to * 1e7);
      {static const GUID no_format = {0}; IMFSourceReader_SetCurrentPosition(reader, &no_format, &at);}
      // Decoded up to the time asked (a seek lands on the key frame before it), the last one shown.
      bool shown = false;
      for (;;) {
        DWORD index = 0, flags = 0;
        LONGLONG time = 0;
        IMFSample* sample = NULL;
        if (FAILED(IMFSourceReader_ReadSample(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &index, &flags, &time, &sample)) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) break;
        type_changed(reader, flags, &w, &h, &stride);
        if (!sample) continue;
        if (time / 1e7 + .001 >= seek_to || !shown) {
          take_picture(v, sample, w, h, stride, frame);
          shown = true;
        }
        if (time / 1e7 + .001 >= seek_to) { IMFSample_Release(sample); break; }
        IMFSample_Release(sample);
      }
      if (shown) hand_over(v, frame);
      next_time = -1;
      continue;
    }
    if (!playing) { Sleep(10); continue; }
    if (!waiting) {
      DWORD index = 0, flags = 0;
      LONGLONG time = 0;
      if (FAILED(IMFSourceReader_ReadSample(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &index, &flags, &time, &waiting)) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
        if (waiting) { IMFSample_Release(waiting); waiting = NULL; }
        // The end: it stops on its last frame; Play starts it again from the beginning.
        EnterCriticalSection(&v->lock);
        v->base = v->duration, v->playing = false, v->ended = true;
        LeaveCriticalSection(&v->lock);
        continue;
      }
      next_time = time;
      type_changed(reader, flags, &w, &h, &stride);
      if (!waiting) continue;
    }
    double due = next_time / 1e7;
    if (now + .002 < due) { double left = due - now; Sleep(left > .02 ? 15 : (DWORD)(left * 1000) + 1); continue; }
    take_picture(v, waiting, w, h, stride, frame);
    IMFSample_Release(waiting);
    waiting = NULL;
    hand_over(v, frame);
  }
  if (waiting) IMFSample_Release(waiting);
  free(frame);
  if (given) IMFMediaType_Release(given);
  if (wanted) IMFMediaType_Release(wanted);
  if (attributes) IMFAttributes_Release(attributes);
  if (reader) IMFSourceReader_Release(reader);
  if (started) mf.shutdown();
  if (com) CoUninitialize();
  if (!ok) InterlockedExchange(&v->state, -1);
  return 0;
}

static clip_viewer* viewer_open(const char* path, bool muted) {
  if (!mf_load()) return NULL;
  clip_viewer* v = calloc(1, sizeof(*v));
  if (!v || !MultiByteToWideChar(CP_UTF8, 0, path, -1, v->path, 600)) { free(v); return NULL; }
  v->volume = 1, v->muted = muted;
  InitializeCriticalSection(&v->lock);
  v->thread = CreateThread(NULL, 0, viewer_thread, v, 0, NULL);
  if (!v->thread) { DeleteCriticalSection(&v->lock); free(v); return NULL; }
  return v;
}
clip_viewer* clip_viewer_open(const char* path) { return viewer_open(path, false); }
clip_viewer* clip_viewer_open_muted(const char* path) { return viewer_open(path, true); }
void clip_viewer_close(tcontext* ctx, clip_viewer* v) {
  if (!v) return;
  v->stop = 1;
  if (v->thread) { WaitForSingleObject(v->thread, 5000); CloseHandle(v->thread); }
  if (v->out) {
    waveOutReset(v->out);
    if (v->header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(v->out, &v->header, sizeof(v->header));
    waveOutClose(v->out);
  }
  if (v->tex_holder) {
    vkDeviceWaitIdle(ctx->device);
    animated_background_close(ctx, v->tex_holder);
    destroy_texture(ctx, v->tex);
  }
  DeleteCriticalSection(&v->lock);
  free(v->latest);
  free(v->sound);
  free(v);
}
int clip_viewer_update(tcontext* ctx, clip_viewer* v) {
  if (!v) return -1;
  LONG state = InterlockedCompareExchange(&v->state, 0, 0);
  if (state != 1) return state;
  if (!v->tex_holder) {
    v->tex_holder = animated_texture_create(ctx, v->w, v->h, &v->tex);
    if (!v->tex_holder) { InterlockedExchange(&v->state, -1); return -1; }
    v->shown_seq = -1;
  }
  LONG seq = InterlockedCompareExchange(&v->latest_seq, 0, 0);
  if (seq != v->shown_seq) {
    EnterCriticalSection(&v->lock);
    if (animated_texture_upload(ctx, v->tex_holder, v->latest)) v->shown_seq = seq;
    LeaveCriticalSection(&v->lock);
  }
  return 1;
}
texture* clip_viewer_texture(const clip_viewer* v, int* w, int* h) {
  if (w) *w = v ? v->w : 0;
  if (h) *h = v ? v->h : 0;
  return v ? v->tex : NULL;
}
double clip_viewer_duration(const clip_viewer* v) { return v ? v->duration : 0; }
double clip_viewer_position(const clip_viewer* v) {
  if (!v) return 0;
  EnterCriticalSection((CRITICAL_SECTION*)&v->lock);
  double at = clock_at(v);
  LeaveCriticalSection((CRITICAL_SECTION*)&v->lock);
  return at;
}
bool clip_viewer_playing(const clip_viewer* v) { return v && v->playing; }
void clip_viewer_play(clip_viewer* v, bool play) {
  if (!v || InterlockedCompareExchange(&v->state, 0, 0) != 1) return;
  EnterCriticalSection(&v->lock);
  if (play && !v->playing) {
    if (v->ended || v->base >= v->duration - .05) { v->base = 0, v->seek_to = 0, v->seek_asked = true; }
    v->ended = false, v->playing = true, v->since = now_seconds();
    sound_from(v, v->base);
  } else if (!play && v->playing) {
    v->base = clock_at(v), v->playing = false;
    sound_from(v, v->base);
  }
  LeaveCriticalSection(&v->lock);
}
void clip_viewer_seek(clip_viewer* v, double seconds) {
  if (!v || InterlockedCompareExchange(&v->state, 0, 0) != 1) return;
  if (seconds < 0) seconds = 0;
  if (seconds > v->duration) seconds = v->duration;
  EnterCriticalSection(&v->lock);
  v->base = seconds, v->since = now_seconds(), v->seek_to = seconds, v->seek_asked = true, v->ended = false;
  sound_from(v, seconds);
  LeaveCriticalSection(&v->lock);
}
// Dragging the playhead: the picture follows, the sound stays quiet until it is let go (sound restarted at every step
// of a drag is a burst of noise).
void clip_viewer_scrub(clip_viewer* v, double seconds) {
  if (!v || InterlockedCompareExchange(&v->state, 0, 0) != 1) return;
  if (seconds < 0) seconds = 0;
  if (seconds > v->duration) seconds = v->duration;
  EnterCriticalSection(&v->lock);
  if (!v->scrubbing) {
    v->scrubbing = true, v->was_playing = v->playing;
    v->playing = false;
    sound_from(v, 0);  // not playing: only stops it
  }
  v->base = seconds, v->seek_to = seconds, v->seek_asked = true, v->ended = false;
  LeaveCriticalSection(&v->lock);
}
void clip_viewer_scrub_end(clip_viewer* v) {
  if (!v || !v->scrubbing) return;
  EnterCriticalSection(&v->lock);
  v->scrubbing = false;
  if (v->was_playing && v->base < v->duration - .05) {
    v->playing = true, v->since = now_seconds();
    sound_from(v, v->base);
  }
  LeaveCriticalSection(&v->lock);
}
void clip_viewer_volume(clip_viewer* v, float volume) {
  if (!v) return;
  v->volume = volume < 0 ? 0 : volume > 1 ? 1 : volume;
  EnterCriticalSection(&v->lock);
  if (v->out) {
    DWORD level = (DWORD)(v->volume * 0xffff);
    waveOutSetVolume(v->out, level | level << 16);
  }
  LeaveCriticalSection(&v->lock);
}
// "--clip-view-test <mp4>" (launcher.c): opens a file as the player would, plays it for two seconds and tells what
// it got, without a window. 0 when it played.
int clip_viewer_test(const char* path) {
  clip_viewer* v = clip_viewer_open(path);
  if (!v) { printf("open failed\n"); return 1; }
  for (int i = 0; i < 500 && InterlockedCompareExchange(&v->state, 0, 0) == 0; i++) Sleep(10);
  LONG state = InterlockedCompareExchange(&v->state, 0, 0);
  LONG first = v->latest_seq;
  Sleep(2000);
  LONG frames = v->latest_seq - first;
  clip_viewer_seek(v, v->duration * .5);
  Sleep(300);
  printf("state %ld  picture %dx%d  length %.2f s  sound %zu frames at %d  frames in 2 s: %ld  position after seek %.2f\n", state, v->w, v->h, v->duration, v->sound_frames, v->rate, frames, clip_viewer_position(v));
  v->stop = 1;
  WaitForSingleObject(v->thread, 5000);
  if (v->out) { waveOutReset(v->out); if (v->header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(v->out, &v->header, sizeof(v->header)); waveOutClose(v->out); }
  return state == 1 && frames > 10 ? 0 : 1;
}
#else
int clip_viewer_test(const char* path) { (void)path; return 1; }
clip_viewer* clip_viewer_open(const char* path) { (void)path; return NULL; }
clip_viewer* clip_viewer_open_muted(const char* path) { (void)path; return NULL; }
void clip_viewer_close(tcontext* ctx, clip_viewer* v) { (void)ctx, (void)v; }
int clip_viewer_update(tcontext* ctx, clip_viewer* v) { (void)ctx, (void)v; return -1; }
texture* clip_viewer_texture(const clip_viewer* v, int* w, int* h) { (void)v; if (w) *w = 0; if (h) *h = 0; return NULL; }
double clip_viewer_duration(const clip_viewer* v) { (void)v; return 0; }
double clip_viewer_position(const clip_viewer* v) { (void)v; return 0; }
bool clip_viewer_playing(const clip_viewer* v) { (void)v; return false; }
void clip_viewer_play(clip_viewer* v, bool play) { (void)v, (void)play; }
void clip_viewer_seek(clip_viewer* v, double seconds) { (void)v, (void)seconds; }
void clip_viewer_volume(clip_viewer* v, float volume) { (void)v, (void)volume; }
void clip_viewer_scrub(clip_viewer* v, double seconds) { (void)v, (void)seconds; }
void clip_viewer_scrub_end(clip_viewer* v) { (void)v; }
#endif
