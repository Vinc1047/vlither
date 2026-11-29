#include "audio_capture.h"

#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <time.h>
double audio_capture_clock(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec + now.tv_nsec / 1e9;
}
void audio_capture_set(int target) { (void)target; }
int audio_capture_state(void) { return AUDIO_STATE_OFF; }
int audio_capture_rate(void) { return 0; }
int16_t* audio_capture_read(double from, double to, size_t* frames) {
  (void)from;
  (void)to;
  *frames = 0;
  return NULL;
}
void audio_capture_shutdown(void) {}
#else
#define COBJMACROS
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <math.h>

// The interfaces' names, spelled out here: the headers only declare them.
static const GUID guid_device_enumerator = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID guid_device_enumerator_interface = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const GUID guid_audio_client = {0x1CB9AD4C, 0xDBFA, 0x4c32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const GUID guid_capture_client = {0xC8ADBD64, 0xE71E, 0x48a0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
static const GUID guid_activation_handler = {0x41D949AB, 0x9862, 0x444A, {0x80, 0xF6, 0xC2, 0x61, 0x33, 0x4D, 0xA5, 0xEB}};
static const GUID guid_agile_object = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
static const GUID guid_unknown = {0x00000000, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID guid_float_samples = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID guid_pcm_samples = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

// One process's sound alone (Windows 10 2004 and later): what the activation takes.
typedef struct process_loopback_params {
  DWORD activation;  // 1: process loopback
  DWORD process;
  DWORD mode;        // 0: the process and those it started; 1: everything but them
} process_loopback_params;
HRESULT WINAPI ActivateAudioInterfaceAsync(LPCWSTR device, REFIID riid, PROPVARIANT* params, IActivateAudioInterfaceCompletionHandler* handler,
                                           IActivateAudioInterfaceAsyncOperation** operation);

double audio_capture_clock(void) {
  static LARGE_INTEGER frequency;
  LARGE_INTEGER count;
  if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
  QueryPerformanceCounter(&count);
  return (double)count.QuadPart / (double)frequency.QuadPart;
}

// ---- what is kept (under the lock) ---------------------------------------------
#define KEPT_SECONDS 75
static CRITICAL_SECTION lock_handle;
static bool lock_ready;
static void lock(void) { EnterCriticalSection(&lock_handle); }
static void unlock(void) { LeaveCriticalSection(&lock_handle); }
// A ring of sample frames, numbered from the clock's zero: frame n plays at n / rate seconds.
// Everything below `head` has been written or is silence; the ring holds the last `room` of them.
static struct {
  int16_t* samples;
  int64_t head, room;
  int rate, state;
} kept;
static volatile LONG wanted_target;
static HANDLE thread_handle;
static volatile LONG quit;

// Silence up to `until`, so that two sources can add into the same stretch.
static void kept_extend(int64_t until) {
  if (until <= kept.head) return;
  int64_t from = kept.head;
  if (until - from > kept.room) from = until - kept.room;
  for (int64_t n = from; n < until;) {
    int64_t at = n % kept.room, run = kept.room - at;
    if (run > until - n) run = until - n;
    memset(kept.samples + at * 2, 0, (size_t)run * 4);
    n += run;
  }
  kept.head = until;
}
// Adds stereo samples at frame `at`. What is older than the ring holds is dropped.
static void kept_add(int64_t at, const int16_t* samples, int64_t frames) {
  lock();
  if (kept.samples && frames > 0) {
    kept_extend(at + frames);
    for (int64_t i = 0; i < frames; i++) {
      int64_t n = at + i;
      if (n < 0 || n < kept.head - kept.room) continue;
      int16_t* out = kept.samples + (n % kept.room) * 2;
      for (int channel = 0; channel < 2; channel++) {
        int sum = out[channel] + samples[i * 2 + channel];
        out[channel] = (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
      }
    }
  }
  unlock();
}

// ---- a source: one stream of sound from Windows ----------------------------------
typedef struct source {
  IAudioClient* client;
  IAudioCaptureClient* capture;
  HANDLE event;
  int rate, channels, bytes;  // bytes a sample
  bool floating;
  int64_t at;                 // where its next sample frame goes in the ring
  bool placed;
  double phase;               // between two of its frames, when its rate is not the ring's
  int16_t last[2];
  int16_t* scratch;
  size_t scratch_frames;
} source;

static void source_close(source* s) {
  if (s->client) IAudioClient_Stop(s->client);
  if (s->capture) IAudioCaptureClient_Release(s->capture);
  if (s->client) IAudioClient_Release(s->client);
  if (s->event) CloseHandle(s->event);
  free(s->scratch);
  memset(s, 0, sizeof(*s));
}
static bool source_format(source* s, const WAVEFORMATEX* format) {
  s->rate = (int)format->nSamplesPerSec;
  s->channels = format->nChannels;
  s->bytes = format->wBitsPerSample / 8;
  s->floating = format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
  bool pcm = format->wFormatTag == WAVE_FORMAT_PCM;
  if (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE && format->cbSize >= 22) {
    const WAVEFORMATEXTENSIBLE* extended = (const WAVEFORMATEXTENSIBLE*)format;
    s->floating = !memcmp(&extended->SubFormat, &guid_float_samples, sizeof(GUID));
    pcm = !memcmp(&extended->SubFormat, &guid_pcm_samples, sizeof(GUID));
  }
  return s->rate >= 8000 && s->rate <= 192000 && s->channels >= 1 && ((s->floating && s->bytes == 4) || (pcm && (s->bytes == 2 || s->bytes == 3 || s->bytes == 4)));
}
static bool source_start(source* s, DWORD flags, const WAVEFORMATEX* format) {
  if (!source_format(s, format)) return false;
  if (FAILED(IAudioClient_Initialize(s->client, AUDCLNT_SHAREMODE_SHARED, flags, 2000000, 0, format, NULL))) return false;
  if (flags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK) {
    s->event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!s->event || FAILED(IAudioClient_SetEventHandle(s->client, s->event))) return false;
  }
  if (FAILED(IAudioClient_GetService(s->client, &guid_capture_client, (void**)&s->capture))) return false;
  return SUCCEEDED(IAudioClient_Start(s->client));
}
// Everything the computer plays: loopback of the default output.
static bool source_open_everything(source* s) {
  IMMDeviceEnumerator* devices = NULL;
  IMMDevice* device = NULL;
  WAVEFORMATEX* format = NULL;
  bool ok = false;
  if (SUCCEEDED(CoCreateInstance(&guid_device_enumerator, NULL, CLSCTX_ALL, &guid_device_enumerator_interface, (void**)&devices)) &&
      SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(devices, eRender, eConsole, &device)) &&
      SUCCEEDED(IMMDevice_Activate(device, &guid_audio_client, CLSCTX_ALL, NULL, (void**)&s->client)) && SUCCEEDED(IAudioClient_GetMixFormat(s->client, &format)))
    ok = source_start(s, AUDCLNT_STREAMFLAGS_LOOPBACK, format);
  if (format) CoTaskMemFree(format);
  if (device) IMMDevice_Release(device);
  if (devices) IMMDeviceEnumerator_Release(devices);
  if (!ok) source_close(s);
  return ok;
}

// The answer to an activation, which Windows gives on a thread of its own.
typedef struct activation {
  IActivateAudioInterfaceCompletionHandler handler;
  IAgileObjectVtbl* agile;  // unused: the object only says it may be called from any thread
  LONG references;
  HANDLE done;
} activation;
static HRESULT STDMETHODCALLTYPE activation_query(IActivateAudioInterfaceCompletionHandler* self, REFIID id, void** out) {
  if (!memcmp(id, &guid_unknown, sizeof(GUID)) || !memcmp(id, &guid_activation_handler, sizeof(GUID)) || !memcmp(id, &guid_agile_object, sizeof(GUID))) {
    *out = self;
    InterlockedIncrement(&((activation*)self)->references);
    return S_OK;
  }
  *out = NULL;
  return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE activation_add(IActivateAudioInterfaceCompletionHandler* self) { return (ULONG)InterlockedIncrement(&((activation*)self)->references); }
static ULONG STDMETHODCALLTYPE activation_release(IActivateAudioInterfaceCompletionHandler* self) { return (ULONG)InterlockedDecrement(&((activation*)self)->references); }
static HRESULT STDMETHODCALLTYPE activation_completed(IActivateAudioInterfaceCompletionHandler* self, IActivateAudioInterfaceAsyncOperation* operation) {
  (void)operation;
  SetEvent(((activation*)self)->done);
  return S_OK;
}
static IActivateAudioInterfaceCompletionHandlerVtbl activation_methods = {activation_query, activation_add, activation_release, activation_completed};
// This game's own sound alone, or (without_it) everything else the computer plays.
// Not on Windows before 10 version 2004: false then.
static bool source_open_game(source* s, bool without_it) {
  static activation answer;  // outlives the call: Windows may still hold it for a moment
  answer.handler.lpVtbl = &activation_methods;
  answer.references = 1;
  answer.done = CreateEventW(NULL, FALSE, FALSE, NULL);
  if (!answer.done) return false;
  process_loopback_params params = {1, GetCurrentProcessId(), without_it ? 1 : 0};
  PROPVARIANT wrapped;
  memset(&wrapped, 0, sizeof(wrapped));
  wrapped.vt = VT_BLOB;
  wrapped.blob.cbSize = sizeof(params);
  wrapped.blob.pBlobData = (BYTE*)&params;
  IActivateAudioInterfaceAsyncOperation* operation = NULL;
  IUnknown* result = NULL;
  HRESULT outcome = E_FAIL;
  bool ok = false;
  if (SUCCEEDED(ActivateAudioInterfaceAsync(L"VAD\\Process_Loopback", &guid_audio_client, &wrapped, &answer.handler, &operation)) &&
      WaitForSingleObject(answer.done, 3000) == WAIT_OBJECT_0 && SUCCEEDED(IActivateAudioInterfaceAsyncOperation_GetActivateResult(operation, &outcome, &result)) &&
      SUCCEEDED(outcome) && result && SUCCEEDED(IUnknown_QueryInterface(result, &guid_audio_client, (void**)&s->client))) {
    // This kind of stream has no format of its own: it is asked for in ours.
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, 48000, 48000 * 4, 4, 16, 0};
    ok = source_start(s, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, &format);
  }
  if (result) IUnknown_Release(result);
  if (operation) IActivateAudioInterfaceAsyncOperation_Release(operation);
  CloseHandle(answer.done);
  if (!ok) source_close(s);
  return ok;
}

static int16_t sample_at(const source* s, const BYTE* data, UINT32 frame, int channel) {
  if (channel >= s->channels) channel = 0;
  const BYTE* p = data + ((size_t)frame * s->channels + channel) * s->bytes;
  if (s->floating) {
    float value;
    memcpy(&value, p, 4);
    return (int16_t)(value >= 1 ? 32767 : value <= -1 ? -32768 : value * 32767);
  }
  // Whole numbers: the two highest bytes are the sample.
  return (int16_t)(p[s->bytes - 2] | p[s->bytes - 1] << 8);
}
// Takes what the source has ready and adds it to the ring where the clock says it belongs.
static void source_drain(source* s, int rate) {
  for (;;) {
    UINT32 next = 0, frames = 0;
    DWORD flags = 0;
    BYTE* data = NULL;
    if (FAILED(IAudioCaptureClient_GetNextPacketSize(s->capture, &next)) || !next) return;
    if (FAILED(IAudioCaptureClient_GetBuffer(s->capture, &data, &frames, &flags, NULL, NULL))) return;
    // In the ring's rate, this many frames.
    size_t out_frames = (size_t)((double)frames * rate / s->rate + 2);
    if (out_frames > s->scratch_frames) {
      int16_t* grown = realloc(s->scratch, out_frames * 4);
      if (grown) {
        s->scratch = grown;
        s->scratch_frames = out_frames;
      }
    }
    size_t made = 0;
    if (s->scratch && out_frames <= s->scratch_frames) {
      bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
      if (s->rate == rate) {
        for (UINT32 i = 0; i < frames; i++) {
          s->scratch[i * 2] = silent ? 0 : sample_at(s, data, i, 0);
          s->scratch[i * 2 + 1] = silent ? 0 : sample_at(s, data, i, 1);
        }
        made = frames;
      } else {
        // Another rate than the ring's: each frame of ours lies between two of its.
        double step = (double)s->rate / rate;
        while (s->phase < frames && made < s->scratch_frames) {
          int index = (int)s->phase;  // 0 is the frame kept from the packet before
          double part = s->phase - index;
          for (int channel = 0; channel < 2; channel++) {
            int16_t before = index == 0 ? s->last[channel] : silent ? 0 : sample_at(s, data, (UINT32)index - 1, channel);
            int16_t after = silent ? 0 : sample_at(s, data, (UINT32)index, channel);
            s->scratch[made * 2 + channel] = (int16_t)(before + (after - before) * part);
          }
          made++;
          s->phase += step;
        }
        s->phase -= frames;
        for (int channel = 0; channel < 2; channel++) s->last[channel] = silent || !frames ? 0 : sample_at(s, data, frames - 1, channel);
      }
    }
    IAudioCaptureClient_ReleaseBuffer(s->capture, frames);
    // These frames ended about now. Windows hands nothing over while nothing plays, so the place
    // is taken from the clock again whenever it has run away from where the last packet ended.
    int64_t ends = (int64_t)(audio_capture_clock() * rate);
    if (!s->placed || llabs(ends - (s->at + (int64_t)made)) > rate / 10) s->at = ends - (int64_t)made;
    s->placed = true;
    kept_add(s->at, s->scratch, (int64_t)made);
    s->at += (int64_t)made;
  }
}

static DWORD WINAPI capture_main(void* unused) {
  (void)unused;
  CoInitializeEx(NULL, COINIT_MULTITHREADED);
  int running = AUDIO_OFF;
  source sources[1];
  memset(sources, 0, sizeof(sources));
  int source_count = 0;
  while (!quit) {
    int target = (int)wanted_target;
    if (target != running) {
      for (int i = 0; i < source_count; i++) source_close(&sources[i]);
      source_count = 0;
      running = target;
      int state = AUDIO_STATE_OFF;
      if (target != AUDIO_OFF) {
        state = AUDIO_STATE_ON;
        // The game alone, or everything but the game, is one program's sound told apart.
        bool opened = target != AUDIO_EVERYTHING && source_open_game(&sources[0], target == AUDIO_SYSTEM);
        if (!opened) {
          // An older Windows cannot tell them apart: everything the computer plays it is.
          if (target != AUDIO_EVERYTHING) state = AUDIO_STATE_ALL_INSTEAD;
          opened = source_open_everything(&sources[0]);
        }
        if (!opened) state = AUDIO_STATE_FAILED;
        else source_count = 1;
      }
      lock();
      free(kept.samples);
      kept.samples = NULL;
      kept.rate = source_count ? sources[0].rate : 0;
      kept.room = (int64_t)kept.rate * KEPT_SECONDS;
      kept.head = (int64_t)(audio_capture_clock() * kept.rate);
      if (kept.rate) kept.samples = calloc((size_t)kept.room, 4);
      if (kept.rate && !kept.samples) {
        kept.rate = 0;
        state = AUDIO_STATE_FAILED;
      }
      kept.state = state;
      int rate = kept.rate;
      unlock();
      if (!rate) {
        for (int i = 0; i < source_count; i++) source_close(&sources[i]);
        source_count = 0;
      }
    }
    if (!source_count) {
      Sleep(50);
      continue;
    }
    for (int i = 0; i < source_count; i++) source_drain(&sources[i], kept.rate);
    // Silence counts as sound: the ring keeps up with the clock while nothing plays.
    lock();
    kept_extend((int64_t)((audio_capture_clock() - .25) * kept.rate));
    unlock();
    if (sources[0].event) WaitForSingleObject(sources[0].event, 10);
    else Sleep(10);
  }
  for (int i = 0; i < source_count; i++) source_close(&sources[i]);
  CoUninitialize();
  return 0;
}

void audio_capture_set(int target) {
  if (target < AUDIO_OFF || target >= AUDIO_TARGETS) target = AUDIO_OFF;
  if (!thread_handle) {
    if (target == AUDIO_OFF) return;
    if (!lock_ready) {
      InitializeCriticalSection(&lock_handle);
      lock_ready = true;
    }
    quit = 0;
    wanted_target = target;
    thread_handle = CreateThread(NULL, 0, capture_main, NULL, 0, NULL);
    return;
  }
  wanted_target = target;
}
int audio_capture_state(void) {
  if (!lock_ready) return AUDIO_STATE_OFF;
  lock();
  int state = kept.state;
  unlock();
  return state;
}
int audio_capture_rate(void) {
  if (!lock_ready) return 0;
  lock();
  int rate = kept.rate;
  unlock();
  return rate;
}
int16_t* audio_capture_read(double from, double to, size_t* frames) {
  *frames = 0;
  if (!lock_ready || to <= from) return NULL;
  lock();
  int16_t* out = NULL;
  if (kept.samples && kept.rate) {
    int64_t first = (int64_t)(from * kept.rate), count = (int64_t)((to - from) * kept.rate);
    if (count > 0 && count <= (int64_t)kept.rate * 3600 && (out = calloc((size_t)count, 4)) != NULL) {
      for (int64_t i = 0; i < count; i++) {
        int64_t n = first + i;
        if (n < 0 || n >= kept.head || n < kept.head - kept.room) continue;
        memcpy(out + i * 2, kept.samples + (n % kept.room) * 2, 4);
      }
      *frames = (size_t)count;
    }
  }
  unlock();
  return out;
}
void audio_capture_shutdown(void) {
  if (!thread_handle) return;
  quit = 1;
  WaitForSingleObject(thread_handle, 5000);
  CloseHandle(thread_handle);
  thread_handle = NULL;
  lock();
  free(kept.samples);
  kept.samples = NULL;
  kept.rate = 0;
  kept.state = AUDIO_STATE_OFF;
  unlock();
}
#endif
