#include "music_audio.h"
#include <string.h>

#ifndef _WIN32
bool music_audio_levels(unsigned process, float* bands) {
  (void)process;
  memset(bands, 0, sizeof(float) * MUSIC_AUDIO_BANDS);
  return false;
}
void music_audio_shutdown(void) {}
#else
#define COBJMACROS
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <math.h>
#include <stdlib.h>
#include <stdint.h>

static const GUID guid_audio_client = {0x1CB9AD4C, 0xDBFA, 0x4c32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const GUID guid_capture_client = {0xC8ADBD64, 0xE71E, 0x48a0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
static const GUID guid_activation_handler = {0x41D949AB, 0x9862, 0x444A, {0x80, 0xF6, 0xC2, 0x61, 0x33, 0x4D, 0xA5, 0xEB}};
static const GUID guid_agile_object = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
static const GUID guid_unknown = {0x00000000, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

typedef struct { DWORD activation, process, mode; } loopback_params;  // 1: process loopback; mode 0: with its children
typedef HRESULT(WINAPI* activate_fn)(LPCWSTR, REFIID, PROPVARIANT*, IActivateAudioInterfaceCompletionHandler*, IActivateAudioInterfaceAsyncOperation**);

enum { RATE = 48000, FFT = 2048, RING = 4096 };
static const float LOW_HZ = 40, HIGH_HZ = 16000;

static CRITICAL_SECTION guard;
static INIT_ONCE guard_once = INIT_ONCE_STATIC_INIT;
static HANDLE worker;
static volatile LONG wanted_process, quit;
static volatile LONGLONG asked_at;  // GetTickCount64 of the last ask
static float shared_bands[MUSIC_AUDIO_BANDS];
static bool shared_live;

static BOOL CALLBACK guard_init(PINIT_ONCE once, void* param, void** context) {
  (void)once; (void)param; (void)context;
  InitializeCriticalSection(&guard);
  return TRUE;
}

// The activation's answer comes on a thread of Windows' own.
typedef struct { IActivateAudioInterfaceCompletionHandler handler; LONG references; HANDLE done; } activation;
static HRESULT STDMETHODCALLTYPE act_query(IActivateAudioInterfaceCompletionHandler* self, REFIID id, void** out) {
  if (!memcmp(id, &guid_unknown, sizeof(GUID)) || !memcmp(id, &guid_activation_handler, sizeof(GUID)) || !memcmp(id, &guid_agile_object, sizeof(GUID))) {
    *out = self;
    InterlockedIncrement(&((activation*)self)->references);
    return S_OK;
  }
  *out = NULL;
  return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE act_add(IActivateAudioInterfaceCompletionHandler* self) { return (ULONG)InterlockedIncrement(&((activation*)self)->references); }
static ULONG STDMETHODCALLTYPE act_release(IActivateAudioInterfaceCompletionHandler* self) { return (ULONG)InterlockedDecrement(&((activation*)self)->references); }
static HRESULT STDMETHODCALLTYPE act_completed(IActivateAudioInterfaceCompletionHandler* self, IActivateAudioInterfaceAsyncOperation* op) {
  (void)op;
  SetEvent(((activation*)self)->done);
  return S_OK;
}
static IActivateAudioInterfaceCompletionHandlerVtbl act_methods = {act_query, act_add, act_release, act_completed};

typedef struct { IAudioClient* client; IAudioCaptureClient* capture; HANDLE event; } stream;
static void stream_close(stream* s) {
  if (s->client) IAudioClient_Stop(s->client);
  if (s->capture) IAudioCaptureClient_Release(s->capture);
  if (s->client) IAudioClient_Release(s->client);
  if (s->event) CloseHandle(s->event);
  memset(s, 0, sizeof(*s));
}
static bool stream_open(stream* s, DWORD process) {
  static activate_fn activate;
  static bool looked;
  if (!looked) {
    looked = true;
    HMODULE dll = LoadLibraryW(L"mmdevapi.dll");
    if (dll) activate = (activate_fn)(void*)GetProcAddress(dll, "ActivateAudioInterfaceAsync");
  }
  if (!activate) return false;
  static activation answer;  // outlives the call: Windows may hold it a moment longer
  answer.handler.lpVtbl = &act_methods;
  answer.references = 1;
  answer.done = CreateEventW(NULL, FALSE, FALSE, NULL);
  if (!answer.done) return false;
  loopback_params params = {1, process, 0};
  PROPVARIANT wrapped;
  memset(&wrapped, 0, sizeof(wrapped));
  wrapped.vt = VT_BLOB;
  wrapped.blob.cbSize = sizeof(params);
  wrapped.blob.pBlobData = (BYTE*)&params;
  IActivateAudioInterfaceAsyncOperation* op = NULL;
  IUnknown* result = NULL;
  HRESULT outcome = E_FAIL;
  bool ok = false;
  if (SUCCEEDED(activate(L"VAD\\Process_Loopback", &guid_audio_client, &wrapped, &answer.handler, &op)) &&
      WaitForSingleObject(answer.done, 3000) == WAIT_OBJECT_0 && SUCCEEDED(IActivateAudioInterfaceAsyncOperation_GetActivateResult(op, &outcome, &result)) &&
      SUCCEEDED(outcome) && result && SUCCEEDED(IUnknown_QueryInterface(result, &guid_audio_client, (void**)&s->client))) {
    // A process loopback has no format of its own: it is given in the one asked for.
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0};
    s->event = CreateEventW(NULL, FALSE, FALSE, NULL);
    ok = s->event &&
         SUCCEEDED(IAudioClient_Initialize(s->client, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 2000000, 0, &format, NULL)) &&
         SUCCEEDED(IAudioClient_SetEventHandle(s->client, s->event)) &&
         SUCCEEDED(IAudioClient_GetService(s->client, &guid_capture_client, (void**)&s->capture)) && SUCCEEDED(IAudioClient_Start(s->client));
  }
  if (result) IUnknown_Release(result);
  if (op) IActivateAudioInterfaceAsyncOperation_Release(op);
  CloseHandle(answer.done);
  if (!ok) stream_close(s);
  return ok;
}

// Mono samples, newest at ring[(head-1)%RING].
static float ring[RING];
static unsigned head;
static void stream_drain(stream* s) {
  for (;;) {
    UINT32 next = 0, frames = 0;
    DWORD flags = 0;
    BYTE* data = NULL;
    if (FAILED(IAudioCaptureClient_GetNextPacketSize(s->capture, &next)) || !next) return;
    if (FAILED(IAudioCaptureClient_GetBuffer(s->capture, &data, &frames, &flags, NULL, NULL))) return;
    const int16_t* samples = (const int16_t*)data;
    bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
    for (UINT32 i = 0; i < frames; i++) ring[head++ % RING] = silent ? 0 : (samples[i * 2] + samples[i * 2 + 1]) * (1.f / 65536.f);
    IAudioCaptureClient_ReleaseBuffer(s->capture, frames);
  }
}

// In-place radix-2 FFT.
static void fft(float* re, float* im, int n) {
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    double angle = -2 * 3.14159265358979 / len;
    float wr = (float)cos(angle), wi = (float)sin(angle);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int a = i + k, b = a + len / 2;
        float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr; im[a] += ti;
        float nr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = nr;
      }
    }
  }
}

// The newest FFT samples into bands: log-spaced, in dB, with a gentle tilt so highs are not always flat.
static void analyse(float* smoothed) {
  static float re[FFT], im[FFT], window[FFT];
  static bool windowed;
  if (!windowed) {
    for (int i = 0; i < FFT; i++) window[i] = .5f - .5f * cosf(2 * 3.14159265f * i / (FFT - 1));
    windowed = true;
  }
  unsigned start = head - FFT;
  for (int i = 0; i < FFT; i++) { re[i] = ring[(start + i) % RING] * window[i]; im[i] = 0; }
  fft(re, im, FFT);
  const float bin_hz = (float)RATE / FFT;
  for (int b = 0; b < MUSIC_AUDIO_BANDS; b++) {
    float lo = LOW_HZ * powf(HIGH_HZ / LOW_HZ, (float)b / MUSIC_AUDIO_BANDS);
    float hi = LOW_HZ * powf(HIGH_HZ / LOW_HZ, (float)(b + 1) / MUSIC_AUDIO_BANDS);
    int first = (int)(lo / bin_hz), last = (int)(hi / bin_hz);
    if (first < 1) first = 1;
    if (last < first) last = first;
    if (last >= FFT / 2) last = FFT / 2 - 1;
    float peak = 0;
    for (int k = first; k <= last; k++) {
      float power = re[k] * re[k] + im[k] * im[k];
      if (power > peak) peak = power;
    }
    // A full-scale sine with a Hann window peaks at about FFT/4.
    float db = 10 * log10f(peak / ((FFT / 4.f) * (FFT / 4.f)) + 1e-12f);
    db += 3 * log2f(sqrtf(lo * hi) / 1000);  // +3 dB an octave above 1 kHz, less below
    float level = (db + 62) / 56;  // -62 dB .. -6 dB
    level = level < 0 ? 0 : level > 1 ? 1 : level;
    // Rises at once, falls back slowly.
    smoothed[b] = level > smoothed[b] ? level : smoothed[b] * .86f + level * .14f;
  }
}

static DWORD WINAPI capture_main(void* unused) {
  (void)unused;
  CoInitializeEx(NULL, COINIT_MULTITHREADED);
  stream s = {0};
  DWORD running = 0, failed = 0;
  float bands[MUSIC_AUDIO_BANDS] = {0};
  ULONGLONG next_analysis = 0;
  while (!quit) {
    DWORD want = (DWORD)wanted_process;
    if (GetTickCount64() - (ULONGLONG)asked_at > 2000) want = 0;
    if (want != running) {
      stream_close(&s);
      memset(ring, 0, sizeof(ring));
      memset(bands, 0, sizeof(bands));
      running = 0;
      if (want && want != failed) {
        if (stream_open(&s, want)) running = want;
        else failed = want;  // not asked again for this process
      }
      EnterCriticalSection(&guard);
      memset(shared_bands, 0, sizeof(shared_bands));
      shared_live = running != 0;
      LeaveCriticalSection(&guard);
    }
    if (!running) {
      if (!want) failed = 0;
      Sleep(50);
      continue;
    }
    WaitForSingleObject(s.event, 20);
    stream_drain(&s);
    ULONGLONG now = GetTickCount64();
    if (now >= next_analysis) {
      next_analysis = now + 16;
      analyse(bands);
      EnterCriticalSection(&guard);
      memcpy(shared_bands, bands, sizeof(bands));
      LeaveCriticalSection(&guard);
    }
  }
  stream_close(&s);
  CoUninitialize();
  return 0;
}

bool music_audio_levels(unsigned process, float* bands) {
  InitOnceExecuteOnce(&guard_once, guard_init, NULL, NULL);
  InterlockedExchange(&wanted_process, (LONG)process);
  if (process) {
    InterlockedExchange64(&asked_at, (LONGLONG)GetTickCount64());
    if (!worker) {
      quit = 0;
      worker = CreateThread(NULL, 0, capture_main, NULL, 0, NULL);
    }
  }
  EnterCriticalSection(&guard);
  bool live = shared_live && process;
  if (live) memcpy(bands, shared_bands, sizeof(shared_bands));
  else memset(bands, 0, sizeof(float) * MUSIC_AUDIO_BANDS);
  LeaveCriticalSection(&guard);
  return live;
}

void music_audio_shutdown(void) {
  if (!worker) return;
  InterlockedExchange(&quit, 1);
  WaitForSingleObject(worker, 3000);
  CloseHandle(worker);
  worker = NULL;
}
#endif
