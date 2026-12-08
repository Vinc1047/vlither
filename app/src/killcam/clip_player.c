/*
 * File:   app/src/killcam/clip_player.c
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - the clip player and editor; a saved edit belongs to the account signed in (killcam_clip_owner_set)
 */
#include "clip_player.h"
#include "killcam.h"
#include "../ui/social_ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>
#include "../native_dialog.h"
#else
#include <pthread.h>
#include <unistd.h>
#endif

#include "../localization.h"
#include "clip_export.h"
#include "clip_music.h"
#include "clip_saved_music.h"
#include "../ui/clip_delete_confirm.h"
#include "clip_writer.h"
#include "watermark.h"
#include "../../../thermite/src/external/stb/stb_image.h"

// ---- the thread that reads and decodes frames ------------------------------
#ifdef _WIN32
static CRITICAL_SECTION lock_handle;
static HANDLE worker_handle;
static void lock_init(void) { InitializeCriticalSection(&lock_handle); }
static void lock(void) { EnterCriticalSection(&lock_handle); }
static void unlock(void) { LeaveCriticalSection(&lock_handle); }
static void nap(void) { Sleep(2); }
#else
static pthread_mutex_t lock_handle = PTHREAD_MUTEX_INITIALIZER;
static pthread_t worker_handle;
static void lock_init(void) {}
static void lock(void) { pthread_mutex_lock(&lock_handle); }
static void unlock(void) { pthread_mutex_unlock(&lock_handle); }
static void nap(void) { usleep(2000); }
#endif
static bool worker_started;

// Under the lock. One frame is asked for at a time; the answer is that frame's pixels.
static struct {
  bool quit;
  bool asked;             // a frame is wanted and not yet taken up
  bool busy;              // the worker is on one
  char path[260];
  uint32_t offset, length;
  int frame;
  unsigned clip;          // which clip the request and the answer belong to
  uint8_t* pixels;        // the answer: RGBA, width x height; NULL when it could not be read
  int width, height, answered;
  unsigned answered_clip;
  bool ready;
} work;

static void worker_step(void) {
  char path[260];
  uint32_t offset, length;
  int frame;
  unsigned clip;
  lock();
  bool asked = work.asked;
  if (asked) {
    work.asked = false;
    work.busy = true;
    memcpy(path, work.path, sizeof(path));
    offset = work.offset;
    length = work.length;
    frame = work.frame;
    clip = work.clip;
  }
  unlock();
  if (!asked) {
    nap();
    return;
  }
  // The file is opened for this frame alone, so that it can be renamed or deleted in between.
  uint8_t *jpeg = length && length <= 64u * 1024 * 1024 ? malloc(length) : NULL, *pixels = NULL;
  int width = 0, height = 0, channels = 0;
  FILE* file = jpeg ? fopen(path, "rb") : NULL;
  if (file && !fseek(file, (long)offset, SEEK_SET) && fread(jpeg, 1, length, file) == length) pixels = stbi_load_from_memory(jpeg, (int)length, &width, &height, &channels, 4);
  if (file) fclose(file);
  free(jpeg);
  lock();
  if (work.pixels) stbi_image_free(work.pixels);
  work.pixels = pixels;
  work.width = width;
  work.height = height;
  work.answered = frame;
  work.answered_clip = clip;
  work.ready = true;
  work.busy = false;
  unlock();
}
#ifdef _WIN32
static DWORD WINAPI worker_main(void* unused) {
#else
static void* worker_main(void* unused) {
#endif
  (void)unused;
  for (;;) {
    lock();
    bool quit = work.quit;
    unlock();
    if (quit) break;
    worker_step();
  }
  return 0;
}
static void worker_start(void) {
  if (worker_started) return;
  lock_init();
#ifdef _WIN32
  worker_handle = CreateThread(NULL, 0, worker_main, NULL, 0, NULL);
  worker_started = worker_handle != NULL;
#else
  worker_started = pthread_create(&worker_handle, NULL, worker_main, NULL) == 0;
#endif
}

// ---- the clip being played ---------------------------------------------------
#define MAX_CUTS 32
typedef struct clip_cut { double from, to; } clip_cut;      // seconds of the clip that are left out
typedef struct clip_crop { float x0, y0, x1, y1; } clip_crop; // the part of the picture kept, 0 to 1
// What an Undo takes back: the last cut, or the crop as it was before.
typedef struct clip_edit { int kind; clip_crop crop_before; bool cropped_before; } clip_edit;
enum { EDIT_CUT = 1, EDIT_CROP };
// Music laid over the clip: a sound file in memory (16-bit stereo at the rate the clip's sound has), and
// the second of it that plays at the clip's start. It plays for as long as the clip is; what is cut out of
// the clip is not cut out of the music, which goes on over the cut. A muted track is neither played nor saved.
#define MAX_TRACKS 5
#define SOUND_PEAKS 512
typedef struct music_track {
  int16_t* samples;
  size_t frames;
  double offset;
  bool muted;
  float volume;  // 1 is as loud as the file is
  char name[96];
} music_track;
// Sample frames made louder or quieter, kept within what a sample holds.
static void sound_scale(int16_t* buffer, size_t frames, float volume) {
  if (fabsf(volume - 1) < .001f) return;
  for (size_t k = 0; k < frames * 2; k++) {
    float loud = buffer[k] * volume;
    buffer[k] = (int16_t)(loud > 32767 ? 32767 : loud < -32768 ? -32768 : loud);
  }
}

static struct {
  bool open, appearing;
  int owner;
  unsigned clip;         // changes with every clip opened
  char path[260], title[128];
  clip_info info;
  bool playing, failed;
  int direction;         // 1 forward, -1 in reverse
  double position;       // seconds into the clip
  double last_time;      // igGetTime of the frame before, while playing
  float speed;
  int shown;             // the frame on the GPU, -1 before the first
  int asked;             // the frame asked of the worker, -1 when none is under way
  // The edit: what is cut out, and the crop.
  clip_cut cuts[MAX_CUTS];
  int cut_count;
  bool cutting;          // the scissors are on: clicks on the timeline mark a cut
  double cut_from;       // the CLIP START of a cut not yet ended, -1 when none
  int cut_asked;         // the cut whose Restore Cut menu is open
  bool timeline_held;    // the press on the timeline was a mark or a cut's: it does not seek
  bool cropped, cropping, crop_dragging;
  bool cut_dragging;
  clip_crop crop;
  ImVec2 crop_anchor;
  clip_edit edits[MAX_CUTS * 2];
  int edit_count;
  // The sound: the music tracks, whether the clip's own sound is muted (it cannot be removed), and how
  // loud the clip's own sound is along its length, for its picture (made when first drawn).
  music_track tracks[MAX_TRACKS];
  int track_count;
  bool original_muted;
  float original_volume;
  float peaks[SOUND_PEAKS];
  bool peaks_made;
  // What the last save came to, said over the picture for a few seconds.
  char notice[200];
  bool notice_error;
  double notice_until;
} player = {.shown = -1, .asked = -1, .speed = 1, .direction = 1, .cut_from = -1};
static bool account_verified, saved_flag;
// The file of the edit saved last ("clips/..."), for My Clips to flash its row once the player closes.
static char saved_target[260];

// The picture on the GPU: as large as the clip, made again for a clip of another size.
static VkImage image;
static VkImageView view;
static VmaAllocation memory;
static VkDescriptorSet image_set;
static int image_width, image_height;
static bool image_filled, release_wanted;

static double clip_seconds(void) { return player.info.count > 1 ? (player.info.count - 1) / player.info.rate : 0; }
static double cut_before(const clip_cut* cuts, int count, double seconds);

// ---- music -------------------------------------------------------------------------
// The rate all sound is mixed at: the clip's own, or 48000 for a clip that has none.
static int mix_rate(void) { return player.info.audio_rate ? player.info.audio_rate : 48000; }
static bool music_sounding(void) {
  for (int i = 0; i < player.track_count; i++)
    if (!player.tracks[i].muted) return true;
  return false;
}
// Adds the tracks that are not muted to `frames` sample frames, the first of which is sample frame `at`
// of what comes out (the clip without its cuts).
static void music_mix(const music_track* tracks, int count, int rate, uint64_t at, int16_t* buffer, size_t frames) {
  for (int i = 0; i < count; i++) {
    const music_track* track = &tracks[i];
    if (track->muted || !track->samples) continue;
    int64_t first = (int64_t)(track->offset * rate) + (int64_t)at;
    for (size_t k = 0; k < frames; k++) {
      int64_t from = first + (int64_t)k;
      if (from < 0) continue;
      if ((uint64_t)from >= track->frames) break;
      for (int side = 0; side < 2; side++) {
        int sum = buffer[k * 2 + side] + (int)(track->samples[from * 2 + side] * track->volume);
        buffer[k * 2 + side] = (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
      }
    }
  }
}
static void music_clear(void) {
  for (int i = 0; i < player.track_count; i++) free(player.tracks[i].samples);
  memset(player.tracks, 0, sizeof(player.tracks));
  player.track_count = 0;
}
// A track's offset kept where the music covers the clip, or, for music shorter than the clip, where all
// of it is heard.
static void music_clamp(music_track* track) {
  double spare = (double)track->frames / mix_rate() - clip_seconds();
  double low = spare < 0 ? spare : 0, high = spare > 0 ? spare : 0;
  if (track->offset < low) track->offset = low;
  if (track->offset > high) track->offset = high;
}

// ---- the clip's sound ----------------------------------------------------------
// Played while the clip runs forward at its own speed; in reverse, slowed or sped up it is silent.
// The picture's clock leads: the sound starts where the clip is, and starts again when the two part.
static float sound_volume = 1;
static bool sound_muted;
#ifdef _WIN32
#define SOUND_BUFFERS 4
static struct {
  HWAVEOUT out;
  WAVEHDR headers[SOUND_BUFFERS];
  int16_t* buffers[SOUND_BUFFERS];
  size_t buffer_frames;
  FILE* file;
  uint64_t started, next;   // sample frames: where this run began, and what is queued up to
  bool running;
} sound;
static void sound_stop(void) {
  if (!sound.running) return;
  waveOutReset(sound.out);
  for (int i = 0; i < SOUND_BUFFERS; i++) {
    if (sound.headers[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(sound.out, &sound.headers[i], sizeof(WAVEHDR));
    free(sound.buffers[i]);
    sound.buffers[i] = NULL;
  }
  waveOutClose(sound.out);
  if (sound.file) fclose(sound.file);
  memset(&sound, 0, sizeof(sound));
}
static void sound_update(bool wanted) {
  int rate = mix_rate();
  // The clip's own sound unless it is muted, and the music.
  bool original = player.info.audio_rate && !player.original_muted;
  wanted = wanted && (original || music_sounding()) && player.open && player.playing && player.direction > 0 && fabsf(player.speed - 1) < .01f && !sound_muted && sound_volume > .001f;
  uint64_t here = (uint64_t)(player.position * rate);
  if (sound.running) {
    // Where the sound is, against where the picture is: a seek, a cut jumped over or a stall parts them.
    MMTIME played = {.wType = TIME_SAMPLES};
    bool known = waveOutGetPosition(sound.out, &played, sizeof(played)) == MMSYSERR_NOERROR && played.wType == TIME_SAMPLES;
    int64_t apart = known ? (int64_t)(sound.started + played.u.sample) - (int64_t)here : 0;
    if (!wanted || apart > rate / 5 || apart < -rate / 5) sound_stop();
  }
  if (!wanted) return;
  if (!sound.running) {
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, (DWORD)rate, (DWORD)rate * CLIP_AUDIO_BLOCK, CLIP_AUDIO_BLOCK, 16, 0};
    sound.file = original ? fopen(player.path, "rb") : NULL;
    if ((original && !sound.file) || waveOutOpen(&sound.out, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
      if (sound.file) fclose(sound.file);
      memset(&sound, 0, sizeof(sound));
      return;
    }
    sound.buffer_frames = (size_t)rate / 10;
    for (int i = 0; i < SOUND_BUFFERS; i++) sound.buffers[i] = malloc(sound.buffer_frames * CLIP_AUDIO_BLOCK);
    sound.started = sound.next = here;
    sound.running = true;
  }
  // Every buffer that has played is filled with what comes next.
  for (int i = 0; i < SOUND_BUFFERS; i++) {
    WAVEHDR* header = &sound.headers[i];
    if (!sound.buffers[i] || (header->dwFlags & WHDR_INQUEUE) || ((header->dwFlags & WHDR_PREPARED) && !(header->dwFlags & WHDR_DONE))) continue;
    if (header->dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(sound.out, header, sizeof(WAVEHDR));
    // As far as the clip goes; where its own sound ends early or is muted, there is silence under the music.
    uint64_t total = (uint64_t)(clip_seconds() * rate);
    size_t got = sound.next < total ? (total - sound.next < sound.buffer_frames ? (size_t)(total - sound.next) : sound.buffer_frames) : 0;
    if (!got) break;
    memset(sound.buffers[i], 0, got * CLIP_AUDIO_BLOCK);
    if (sound.file) {
      clip_audio_read(sound.file, &player.info, sound.next, got, sound.buffers[i]);
      sound_scale(sound.buffers[i], got, player.original_volume);
    }
    double seconds = (double)sound.next / rate;
    music_mix(player.tracks, player.track_count, rate, (uint64_t)((seconds - cut_before(player.cuts, player.cut_count, seconds)) * rate), sound.buffers[i], got);
    if (sound_volume < .999f)
      for (size_t k = 0; k < got * 2; k++) sound.buffers[i][k] = (int16_t)(sound.buffers[i][k] * sound_volume);
    memset(header, 0, sizeof(*header));
    header->lpData = (LPSTR)sound.buffers[i];
    header->dwBufferLength = (DWORD)(got * CLIP_AUDIO_BLOCK);
    if (waveOutPrepareHeader(sound.out, header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR || waveOutWrite(sound.out, header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) break;
    sound.next += got;
  }
}
#else
static void sound_stop(void) {}
static void sound_update(bool wanted) { (void)wanted; }
#endif

void clip_player_set_verified(bool verified) { account_verified = verified; }
const char* clip_player_saved_target(void) { return saved_target; }
bool clip_player_is_open(void) { return player.open; }
bool clip_player_take_saved(void) {
  bool saved = saved_flag;
  saved_flag = false;
  return saved;
}

// ---- saving an edit (a thread of its own) -------------------------------------
// Under the lock: how far it is, and how it ended.
static struct {
  bool running, cancel, done, ok;
  float progress;
  char target[260];
  // A conversion: its file is somewhere else than the clips folder, and named here as it is told.
  bool converted;
  char shown[260];
} saving;
// The job, owned by the saving thread from its start to its end.
typedef struct save_job {
  char source[260], target[260];
  clip_info info;        // its own copy of the frames' places
  clip_cut cuts[MAX_CUTS];
  int cut_count;
  bool cropped, mark;
  clip_crop crop;
  // A conversion (see convert_start): the format, and the file the player chose, which is not in the
  // clips folder. SAVE_CLIP is the edit saved as a clip of its own.
  int format;
  wchar_t chosen[1024];
  // The sound written: its rate (0: none), whether the clip's own is in it, and the music, which stays
  // the player's (it is not touched while a save runs).
  int audio_rate;
  bool original;
  float original_volume;
  music_track tracks[MAX_TRACKS];
  int track_count;
} save_job;
enum { SAVE_CLIP, SAVE_AVI, SAVE_MP4, SAVE_GIF };
#ifdef _WIN32
static HANDLE save_handle;
#else
static pthread_t save_handle;
#endif
static bool save_joinable;

static bool in_cuts(const clip_cut* cuts, int count, double seconds, double* end) {
  for (int i = 0; i < count; i++)
    if (seconds >= cuts[i].from && seconds < cuts[i].to) {
      if (end) *end = cuts[i].to;
      return true;
    }
  return false;
}
// The seconds cut out before a point of the clip.
static double cut_before(const clip_cut* cuts, int count, double seconds) {
  double removed = 0;
  for (int i = 0; i < count; i++)
    if (cuts[i].from < seconds) removed += fmin(cuts[i].to, seconds) - cuts[i].from;
  return removed;
}
static bool save_run(save_job* job) {
  FILE* source = fopen(job->source, "rb");
  if (!source) return false;
  const clip_info* info = &job->info;
  // Frames are copied as they are unless the picture changes (a crop, or the mark of an unverified
  // account) or is written in another format, which needs its pixels.
  bool foreign = job->format == SAVE_MP4 || job->format == SAVE_GIF;
  bool repaint = job->cropped || job->mark || foreign;
  int left = 0, top = 0, width = info->width, height = info->height;
  if (job->cropped) {
    left = (int)(job->crop.x0 * info->width + .5f);
    top = (int)(job->crop.y0 * info->height + .5f);
    width = ((int)((job->crop.x1 - job->crop.x0) * info->width + .5f)) & ~1;  // even sizes, which every player takes
    height = ((int)((job->crop.y1 - job->crop.y0) * info->height + .5f)) & ~1;
    if (width < 16) width = 16;
    if (height < 16) height = 16;
    if (left + width > info->width) left = info->width - width;
    if (top + height > info->height) top = info->height - height;
    if (left < 0 || top < 0) {
      fclose(source);
      return false;
    }
  }
  clip_stream* out = foreign ? NULL : clip_stream_open(job->target, width, height, job->audio_rate);
  clip_export* converted = foreign ? clip_export_open(job->chosen, job->format == SAVE_GIF ? CLIP_EXPORT_GIF : CLIP_EXPORT_MP4, width, height, info->rate, job->audio_rate) : NULL;
  // The sound of each frame kept goes with it: what plays from that frame to the next.
  size_t sound_room = job->audio_rate ? (size_t)(job->audio_rate / info->rate) + 8 : 0;
  uint64_t music_at = 0;  // sample frames written so far: where the music is
  int16_t* sound = sound_room ? malloc(sound_room * CLIP_AUDIO_BLOCK) : NULL;
  if (!out && !converted) {
    free(sound);
    fclose(source);
    return false;
  }
  uint8_t *jpeg = NULL, *cropped = repaint ? malloc((size_t)width * height * 4) : NULL;
  size_t jpeg_room = 0;
  bool ok = !repaint || cropped;
  uint32_t kept = 0;
  for (uint32_t i = 0; ok && i < info->count; i++) {
    lock();
    bool cancel = saving.cancel;
    saving.progress = (float)i / info->count;
    unlock();
    if (cancel) ok = false;
    if (!ok || in_cuts(job->cuts, job->cut_count, i / info->rate, NULL)) continue;
    uint32_t length = info->lengths[i];
    if (!length || length > 64u * 1024 * 1024) continue;
    if (length > jpeg_room) {
      uint8_t* grown = realloc(jpeg, length);
      if (!grown) { ok = false; break; }
      jpeg = grown;
      jpeg_room = length;
    }
    if (fseek(source, (long)info->offsets[i], SEEK_SET) || fread(jpeg, 1, length, source) != length) continue;  // an unreadable frame is left out
    if (!repaint) {
      ok = clip_stream_add(out, jpeg, length, kept / info->rate);
    } else {
      int w = 0, h = 0, channels = 0;
      uint8_t* pixels = stbi_load_from_memory(jpeg, (int)length, &w, &h, &channels, 4);
      if (!pixels) continue;
      if (w == info->width && h == info->height) {
        for (int y = 0; y < height; y++) memcpy(cropped + (size_t)y * width * 4, pixels + ((size_t)(top + y) * w + left) * 4, (size_t)width * 4);
        if (job->mark) watermark_apply_edit(cropped, width, height);
        if (converted) {
          ok = clip_export_frame(converted, cropped);
        } else {
          size_t encoded_length = 0;
          uint8_t* encoded = clip_encode_jpeg(cropped, width, height, 88, &encoded_length);
          ok = encoded && clip_stream_add(out, encoded, encoded_length, kept / info->rate);
          free(encoded);
        }
      } else {
        // A frame of another size than the clip's is left out, sound and all.
        stbi_image_free(pixels);
        continue;
      }
      stbi_image_free(pixels);
    }
    if (ok) kept++;
    if (ok && sound) {
      uint64_t from = (uint64_t)(i / info->rate * job->audio_rate), until = (uint64_t)((i + 1) / info->rate * job->audio_rate);
      size_t wanted = until > from ? (size_t)(until - from) : 0;
      if (wanted > sound_room) wanted = sound_room;
      // The clip's own sound of this frame, silence where it has none, and the music over it.
      memset(sound, 0, wanted * CLIP_AUDIO_BLOCK);
      if (job->original) {
        clip_audio_read(source, info, from, wanted, sound);
        sound_scale(sound, wanted, job->original_volume);
      }
      music_mix(job->tracks, job->track_count, job->audio_rate, music_at, sound, wanted);
      music_at += wanted;
      if (wanted) ok = converted ? clip_export_audio(converted, sound, wanted) : clip_stream_audio(out, sound, wanted);
    }
    if (out && clip_stream_full(out)) ok = false;
  }
  free(sound);
  free(jpeg);
  free(cropped);
  fclose(source);
  if (converted) return clip_export_close(converted, ok && kept > 0);
  // The moments that are still in, moved up by what was cut before them.
  for (int i = 0; ok && i < info->moment_count; i++) {
    double at = info->moments[i].seconds;
    if (!in_cuts(job->cuts, job->cut_count, at, NULL)) clip_stream_moment(out, info->moments[i].kind, at - cut_before(job->cuts, job->cut_count, at), info->moments[i].name);
  }
  // Closing writes the file out; a failed or cancelled save leaves none.
  bool closed = clip_stream_close(out);
  if (!ok && closed) remove(job->target);
  ok = ok && closed;
  if(ok)clip_context_write(job->target,&info->context);
#ifdef _WIN32
  // A copy for outside the game was written beside the clips under a name of its own, and goes from
  // there to where the player wants it (a path the clips' own writer could not always spell).
  if (ok && job->format == SAVE_AVI) {
    wchar_t written[400];
    ok = MultiByteToWideChar(CP_ACP, 0, job->target, -1, written, 400) > 0 && MoveFileExW(written, job->chosen, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
    if (!ok) remove(job->target);
  }
#endif
  return ok;
}
#ifdef _WIN32
static DWORD WINAPI save_main(void* argument) {
#else
static void* save_main(void* argument) {
#endif
  save_job* job = argument;
  bool ok = save_run(job);
  clip_info_free(&job->info);
  free(job);
  lock();
  saving.ok = ok;
  saving.done = true;
  unlock();
  return 0;
}
static void save_join(void) {
  if (!save_joinable) return;
#ifdef _WIN32
  WaitForSingleObject(save_handle, INFINITE);
  CloseHandle(save_handle);
#else
  pthread_join(save_handle, NULL);
#endif
  save_joinable = false;
}
// The edit's own file in the clips folder: the clip's name with -edit, and a number when that is taken.
// format SAVE_CLIP; any other is a conversion to the file chosen (see convert_start).
static void save_start(int format, const wchar_t* chosen) {
  if (!worker_started) return;
  lock();
  bool running = saving.running;
  unlock();
  if (running) return;
  save_join();
  save_job* job = calloc(1, sizeof(*job));
  if (!job) return;
  const char* name = strrchr(player.path, '/');
  name = name ? name + 1 : player.path;
  char base[160];
  snprintf(base, sizeof(base), "%s", name);
  char* dot = strrchr(base, '.');
  if (dot) *dot = 0;
  // Every saved edit gets its creation time: keeping the source date buried new edits in My Clips.
  int digits = 0;
  if (format == SAVE_CLIP || sscanf(base, "%*[a-z]-%8d", &digits) != 1 || digits < 19700101) {
    time_t now = time(NULL);
    struct tm* local = localtime(&now);
    char stamp[32] = "0";
    if (local) strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local);
    snprintf(base, sizeof(base), "clip-%s", stamp);
  }
  job->format = format;
  if (chosen) wcsncpy(job->chosen, chosen, 1023);
  bool available=format!=SAVE_CLIP;
  for (int attempt = 1; attempt < 200 && format == SAVE_CLIP; attempt++) {
    if (attempt > 1) snprintf(job->target, sizeof(job->target), CLIP_FOLDER "/%s-edit%d.avi", base, attempt);
    else snprintf(job->target, sizeof(job->target), CLIP_FOLDER "/%s-edit.avi", base);
    FILE* taken = fopen(job->target, "rb");
    if (!taken){available=true;break;}
    fclose(taken);
  }
  if(!available){free(job);return;}
  if (format == SAVE_CLIP) killcam_clip_owner_set(job->target);
  // Not a clip's name, so that the list of clips never shows it while it is being written.
  if (format == SAVE_AVI) snprintf(job->target, sizeof(job->target), CLIP_FOLDER "/converting.tmp");
  snprintf(job->source, sizeof(job->source), "%s", player.path);
  job->info = player.info;
  job->info.offsets = malloc(player.info.count * sizeof(uint32_t));
  job->info.lengths = malloc(player.info.count * sizeof(uint32_t));
  job->info.audio_offsets = job->info.audio_lengths = NULL;
  job->info.audio_starts = NULL;
  if (!job->info.offsets || !job->info.lengths) {
    free(job->info.offsets);
    free(job->info.lengths);
    free(job);
    return;
  }
  memcpy(job->info.offsets, player.info.offsets, player.info.count * sizeof(uint32_t));
  memcpy(job->info.lengths, player.info.lengths, player.info.count * sizeof(uint32_t));
  // The sound's places are copied too; without them the edit is saved silent.
  size_t chunks = player.info.audio_chunks;
  job->info.audio_offsets = chunks ? malloc(chunks * sizeof(uint32_t)) : NULL;
  job->info.audio_lengths = chunks ? malloc(chunks * sizeof(uint32_t)) : NULL;
  job->info.audio_starts = chunks ? malloc(chunks * sizeof(uint64_t)) : NULL;
  if (chunks && job->info.audio_offsets && job->info.audio_lengths && job->info.audio_starts) {
    memcpy(job->info.audio_offsets, player.info.audio_offsets, chunks * sizeof(uint32_t));
    memcpy(job->info.audio_lengths, player.info.audio_lengths, chunks * sizeof(uint32_t));
    memcpy(job->info.audio_starts, player.info.audio_starts, chunks * sizeof(uint64_t));
  } else {
    free(job->info.audio_offsets);
    free(job->info.audio_lengths);
    free(job->info.audio_starts);
    job->info.audio_offsets = job->info.audio_lengths = NULL;
    job->info.audio_starts = NULL;
    job->info.audio_rate = 0;
    job->info.audio_chunks = 0;
    job->info.audio_frames = 0;
  }
  // Sound is written when there is any to hear: the clip's own unless muted, and the music not muted.
  job->original = job->info.audio_rate && !player.original_muted;
  job->original_volume = player.original_volume;
  for (int i = 0; i < player.track_count; i++)
    if (!player.tracks[i].muted) job->tracks[job->track_count++] = player.tracks[i];
  job->audio_rate = job->original || job->track_count ? mix_rate() : 0;
  memcpy(job->cuts, player.cuts, sizeof(job->cuts));
  job->cut_count = player.cut_count;
  job->cropped = player.cropped;
  job->crop = player.crop;
  job->mark = !account_verified;
  lock();
  saving.running = true;
  saving.cancel = saving.done = saving.ok = false;
  saving.progress = 0;
  snprintf(saving.target, sizeof(saving.target), "%s", job->target);
  saving.converted = format != SAVE_CLIP;
  saving.shown[0] = 0;
#ifdef _WIN32
  if (chosen) {
    const wchar_t* name = wcsrchr(chosen, L'\\');
    WideCharToMultiByte(CP_UTF8, 0, name ? name + 1 : chosen, -1, saving.shown, sizeof(saving.shown), NULL, NULL);
    saving.shown[sizeof(saving.shown) - 1] = 0;
  }
#endif
  unlock();
#ifdef _WIN32
  save_handle = CreateThread(NULL, 0, save_main, job, 0, NULL);
  save_joinable = save_handle != NULL;
#else
  save_joinable = pthread_create(&save_handle, NULL, save_main, job) == 0;
#endif
  if (!save_joinable) {
    clip_info_free(&job->info);
    free(job);
    lock();
    saving.running = false;
    unlock();
  }
  player.playing = false;
}
// Once per frame: a finished save is told, and the list of clips asked to look again.
static void save_poll(void) {
  if (!worker_started) return;
  bool done, ok, cancelled, converted;
  char target[260], shown[260];
  lock();
  converted = saving.converted;
  memcpy(shown, saving.shown, sizeof(shown));
  done = saving.running && saving.done;
  ok = saving.ok;
  cancelled = saving.cancel;
  memcpy(target, saving.target, sizeof(target));
  if (done) saving.running = false;
  unlock();
  if (!done) return;
  save_join();
  if (ok && converted) {
    // Not a clip of the game's: the list of clips has nothing new to show.
    snprintf(player.notice, sizeof(player.notice), LocalizeText("TEXT_PLAYER_CONVERTED_AS"), shown);
  } else if (ok) {
    const char* name = strrchr(target, '/');
    snprintf(player.notice, sizeof(player.notice), LocalizeText("TEXT_PLAYER_SAVED_AS"), name ? name + 1 : target);
    saved_flag = true;
    snprintf(saved_target, sizeof(saved_target), "%s", target);
  } else {
    snprintf(player.notice, sizeof(player.notice), "%s", LocalizeText(cancelled ? "TEXT_PLAYER_SAVE_CANCELLED" : converted ? "TEXT_PLAYER_CONVERT_FAILED" : "TEXT_PLAYER_SAVE_FAILED"));
  }
  player.notice_error = !ok;
  player.notice_until = igGetTime() + 6;
}
// Convert: asks where to save and in which format (the Videos folder is offered), and writes the clip
// there as it is now, cuts and crop included. The file is not one of the game's clips.
static void convert_start(void) {
#ifdef _WIN32
  static const wchar_t* const endings[3] = {L"mp4", L"gif", L"avi"};
  static const int formats[3] = {SAVE_MP4, SAVE_GIF, SAVE_AVI};
  static const char* const names[3] = {"TEXT_PLAYER_FORMAT_MP4", "TEXT_PLAYER_FORMAT_GIF", "TEXT_PLAYER_FORMAT_AVI"};
  // The list of formats: for each its name, then its pattern, each ended by a zero; a second zero ends the list.
  wchar_t filter[600] = {0}, chosen[1024] = {0}, videos[MAX_PATH] = {0}, title[160];
  size_t at = 0;
  for (int i = 0; i < 3; i++) {
    wchar_t name[160];
    LocalizeNativeText(names[i], name, 160);
    wcscpy(filter + at, name);
    at += wcslen(name) + 1;
    wcscpy(filter + at, L"*.");
    wcscat(filter + at, endings[i]);
    at += wcslen(filter + at) + 1;
  }
  // Offered: the clip's own name.
  const char* name = strrchr(player.path, '/');
  MultiByteToWideChar(CP_ACP, 0, name ? name + 1 : player.path, -1, chosen, 900);
  wchar_t* dot = wcsrchr(chosen, L'.');
  if (dot) *dot = 0;
  LocalizeNativeText("TEXT_PLAYER_CONVERT_TITLE", title, 160);
  OPENFILENAMEW dialog = {0};
  dialog.lStructSize = sizeof(dialog);
  dialog.lpstrFile = chosen;
  dialog.nMaxFile = 1000;
  dialog.lpstrFilter = filter;
  dialog.nFilterIndex = 1;
  dialog.lpstrTitle = title;
  if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_MYVIDEO, NULL, SHGFP_TYPE_CURRENT, videos)) && videos[0]) dialog.lpstrInitialDir = videos;
  // OFN_NOCHANGEDIR: the dialog must not move the working directory, which the game's files are read from.
  dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
  if (!native_save_file(&dialog)) return;
  // The format is what the name ends in; a name with no such ending gets that of the format picked in the list.
  int format = -1;
  dot = wcsrchr(chosen, L'.');
  for (int i = 0; dot && i < 3; i++)
    if (!_wcsicmp(dot + 1, endings[i])) format = formats[i];
  if (format < 0) {
    int picked = dialog.nFilterIndex >= 1 && dialog.nFilterIndex <= 3 ? (int)dialog.nFilterIndex - 1 : 0;
    if (wcslen(chosen) + 5 >= 1000) return;
    wcscat(chosen, L".");
    wcscat(chosen, endings[picked]);
    format = formats[picked];
  }
  save_start(format, chosen);
#endif
}
static bool save_running(float* progress) {
  if (!worker_started) return false;
  lock();
  bool running = saving.running;
  if (progress) *progress = saving.progress;
  unlock();
  return running;
}

void clip_player_close(void) {
  if (!player.open) return;
  // A save under way is given up: its clip is going away with the player.
  if (save_running(NULL)) {
    lock();
    saving.cancel = true;
    unlock();
    save_join();
    lock();
    saving.running = false;
    unlock();
  }
  sound_stop();
  music_clear();
  player.open = false;
  player.playing = false;
  clip_info_free(&player.info);
  // The picture is let go at the next flush, where the GPU is ours.
  release_wanted = true;
}
void clip_player_open(const char* path, const char* title, int owner) {
  clip_player_close();
  clip_info info;
  if (!clip_info_read(path, &info)) return;
  worker_start();
  if (!worker_started) {
    clip_info_free(&info);
    return;
  }
  player.info = info;
  player.open = player.appearing = true;
  player.owner = owner;
  player.clip++;
  snprintf(player.path, sizeof(player.path), "%s", path);
  snprintf(player.title, sizeof(player.title), "%s", title ? title : "");
  player.playing = true;
  player.direction = 1;
  player.failed = false;
  player.position = 0;
  player.last_time = igGetTime();
  player.shown = player.asked = -1;
  player.cut_count = player.edit_count = 0;
  player.cut_from = -1;
  player.cut_dragging=false;
  player.cutting = player.timeline_held = false;
  player.cropped = player.cropping = player.crop_dragging = false;
  player.original_muted = player.peaks_made = false;
  player.original_volume = 1;
  player.notice_until = 0;
  release_wanted = false;
  image_filled = false;
}
void clip_player_moved(const char* from, const char* to) {
  if (!player.open || strcmp(player.path, from)) return;
  // The sound holds the file open: it lets go, and picks up again under the new name.
  sound_stop();
  if (!to) {
    clip_player_close();
    return;
  }
  snprintf(player.path, sizeof(player.path), "%s", to);
}

static void barrier(VkCommandBuffer cmd, VkImageLayout from, VkImageLayout to, VkAccessFlags from_access, VkAccessFlags to_access,
                    VkPipelineStageFlags from_stage, VkPipelineStageFlags to_stage) {
  vkCmdPipelineBarrier(cmd, from_stage, to_stage, 0, 0, NULL, 0, NULL, 1,
                       &(VkImageMemoryBarrier){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                                               .srcAccessMask = from_access,
                                               .dstAccessMask = to_access,
                                               .oldLayout = from,
                                               .newLayout = to,
                                               .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                               .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                               .image = image,
                                               .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}});
}
static void image_release(tenv* env) {
  if (!image) return;
  vkDeviceWaitIdle(env->ctx->device);
  if (image_set) igImplVulkan_RemoveTexture(image_set);
  if (view) vkDestroyImageView(env->ctx->device, view, NULL);
  vmaDestroyImage(env->ctx->allocator, image, memory);
  image = VK_NULL_HANDLE;
  view = VK_NULL_HANDLE;
  image_set = VK_NULL_HANDLE;
  image_width = image_height = 0;
  image_filled = false;
}
static bool image_create(tenv* env, int width, int height) {
  tcontext* ctx = env->ctx;
  if (vmaCreateImage(ctx->allocator,
                     &(VkImageCreateInfo){.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                          .imageType = VK_IMAGE_TYPE_2D,
                                          .format = VK_FORMAT_R8G8B8A8_UNORM,
                                          .extent = {(uint32_t)width, (uint32_t)height, 1},
                                          .mipLevels = 1,
                                          .arrayLayers = 1,
                                          .samples = VK_SAMPLE_COUNT_1_BIT,
                                          .tiling = VK_IMAGE_TILING_OPTIMAL,
                                          .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                          .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
                                          .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED},
                     &(VmaAllocationCreateInfo){.usage = VMA_MEMORY_USAGE_AUTO}, &image, &memory, NULL) != VK_SUCCESS) {
    image = VK_NULL_HANDLE;
    return false;
  }
  if (vkCreateImageView(ctx->device,
                        &(VkImageViewCreateInfo){.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                                                 .image = image,
                                                 .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                                 .format = VK_FORMAT_R8G8B8A8_UNORM,
                                                 .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}},
                        NULL, &view) != VK_SUCCESS) {
    vmaDestroyImage(ctx->allocator, image, memory);
    image = VK_NULL_HANDLE;
    view = VK_NULL_HANDLE;
    return false;
  }
  image_width = width;
  image_height = height;
  return true;
}
// Copies one decoded frame into the picture. False when the GPU had no room for it.
static bool image_upload(tenv* env, const uint8_t* pixels, int width, int height) {
  tcontext* ctx = env->ctx;
  if (image && (width != image_width || height != image_height)) image_release(env);
  bool fresh = image == VK_NULL_HANDLE;
  if (fresh && !image_create(env, width, height)) return false;
  size_t bytes = (size_t)width * height * 4;
  VkBuffer staging;
  VmaAllocation staging_memory;
  VmaAllocationInfo staging_info;
  if (vmaCreateBuffer(ctx->allocator,
                      &(VkBufferCreateInfo){.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                                            .size = bytes,
                                            .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                            .sharingMode = VK_SHARING_MODE_EXCLUSIVE},
                      &(VmaAllocationCreateInfo){.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
                                                 .usage = VMA_MEMORY_USAGE_AUTO},
                      &staging, &staging_memory, &staging_info) != VK_SUCCESS)
    return false;
  memcpy(staging_info.pMappedData, pixels, bytes);
  vmaFlushAllocation(ctx->allocator, staging_memory, 0, VK_WHOLE_SIZE);
  vkResetCommandBuffer(ctx->transfer_cmd, 0);
  vkBeginCommandBuffer(ctx->transfer_cmd, &(VkCommandBufferBeginInfo){.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO});
  // Frames already submitted read the picture before this runs: the queue keeps the order.
  barrier(ctx->transfer_cmd, fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          fresh ? 0 : VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
          fresh ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  vkCmdCopyBufferToImage(ctx->transfer_cmd, staging, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                         &(VkBufferImageCopy){.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {(uint32_t)width, (uint32_t)height, 1}});
  barrier(ctx->transfer_cmd, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  vkEndCommandBuffer(ctx->transfer_cmd);
  vkQueueSubmit(ctx->queue, 1,
                &(VkSubmitInfo){.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &ctx->transfer_cmd},
                ctx->transfer_fence);
  vkWaitForFences(ctx->device, 1, &ctx->transfer_fence, VK_TRUE, UINT64_MAX);
  vkResetFences(ctx->device, 1, &ctx->transfer_fence);
  vmaDestroyBuffer(ctx->allocator, staging, staging_memory);
  if (!image_set) image_set = igImplVulkan_AddTexture(env->usr->r->linear_sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  image_filled = true;
  return true;
}

void clip_player_flush(tenv* env) {
  if (release_wanted) {
    release_wanted = false;
    if (!player.open) image_release(env);
  }
  if (!player.open || !worker_started || !env->usr->r) return;
  save_poll();
  // Time moves on while it plays, in its direction; at either end it stops. What is cut out is jumped over.
  double now = igGetTime(), length = clip_seconds();
  if (player.playing) {
    player.position += fmin(now - player.last_time, .25) * player.speed * player.direction;
    for (int i = 0; i < player.cut_count; i++)
      if (player.position >= player.cuts[i].from && player.position < player.cuts[i].to) player.position = player.direction > 0 ? player.cuts[i].to : player.cuts[i].from - .001;
    if (player.position >= length) {
      player.position = length;
      player.playing = false;
    }
    if (player.position <= 0) {
      player.position = 0;
      if (player.direction < 0) player.playing = false;
    }
  }
  player.last_time = now;
  sound_update(!save_running(NULL));
  int wanted = (int)(player.position * player.info.rate + .5);
  if (wanted < 0) wanted = 0;
  if (wanted >= (int)player.info.count) wanted = (int)player.info.count - 1;

  // The worker's answer, when it is this clip's.
  uint8_t* pixels = NULL;
  int width = 0, height = 0, answered = -1;
  bool ready = false, idle;
  lock();
  if (work.ready) {
    work.ready = false;
    if (work.answered_clip == player.clip) {
      ready = true;
      pixels = work.pixels;
      work.pixels = NULL;
      width = work.width;
      height = work.height;
      answered = work.answered;
    }
  }
  idle = !work.asked && !work.busy;
  unlock();
  if (ready) {
    player.asked = -1;
    if (pixels && width > 0 && height > 0 && image_upload(env, pixels, width, height)) player.shown = answered;
    else if (player.shown < 0) player.failed = true;  // not even a first picture: the file cannot be played
    else player.shown = answered;                     // one frame that cannot be read is skipped
    if (pixels) stbi_image_free(pixels);
  }
  // The frame the clock is at, once the worker is free. Decoding slower than
  // the clip plays simply shows fewer of its frames.
  if (idle && wanted != player.shown && !player.failed) {
    lock();
    snprintf(work.path, sizeof(work.path), "%s", player.path);
    work.offset = player.info.offsets[wanted];
    work.length = player.info.lengths[wanted];
    work.frame = wanted;
    work.clip = player.clip;
    work.asked = true;
    unlock();
    player.asked = wanted;
  }
}

void clip_player_destroy(tenv* env) {
  clip_saved_music_destroy();
  clip_player_close();
  save_join();
  if (worker_started) {
    lock();
    work.quit = true;
    unlock();
#ifdef _WIN32
    WaitForSingleObject(worker_handle, INFINITE);
    CloseHandle(worker_handle);
#else
    pthread_join(worker_handle, NULL);
#endif
    worker_started = false;
  }
  if (work.pixels) stbi_image_free(work.pixels);
  work.pixels = NULL;
  image_release(env);
}

// ---- editing -------------------------------------------------------------------
static bool edited(void) { return player.cut_count > 0 || player.cropped || player.track_count > 0 || player.original_muted || fabsf(player.original_volume - 1) > .001f; }
// Adds a cut.
static void cut_add(double from, double to) {
  if (to < from) {
    double swap = from;
    from = to;
    to = swap;
  }
  from=fmax(0,from);to=fmin(clip_seconds(),to);
  if (to - from < .05 || player.cut_count == MAX_CUTS) return;
  if(to>=clip_seconds())to=nextafter(to,INFINITY); // include the final snapshot at the end boundary
  if (player.edit_count < (int)(sizeof(player.edits) / sizeof(player.edits[0]))) player.edits[player.edit_count++] = (clip_edit){.kind = EDIT_CUT};
  player.cuts[player.cut_count++] = (clip_cut){from, to};
}
// The cut a point of the clip lies in (the last made, where they overlap), -1 when in none.
static int cut_at(double seconds) {
  for (int i = player.cut_count - 1; i >= 0; i--)
    if (seconds >= player.cuts[i].from && seconds < player.cuts[i].to) return i;
  return -1;
}
// Puts back what a cut left out, and takes it off what Undo goes through: its cuts are in the order made.
static void cut_restore(int index) {
  if (index < 0 || index >= player.cut_count) return;
  memmove(&player.cuts[index], &player.cuts[index + 1], (size_t)(player.cut_count - index - 1) * sizeof(player.cuts[0]));
  player.cut_count--;
  for (int i = 0, seen = 0; i < player.edit_count; i++) {
    if (player.edits[i].kind != EDIT_CUT || seen++ != index) continue;
    memmove(&player.edits[i], &player.edits[i + 1], (size_t)(player.edit_count - i - 1) * sizeof(player.edits[0]));
    player.edit_count--;
    break;
  }
}
static void undo(void) {
  if (player.cut_from >= 0) {
    player.cut_from = -1;
    return;
  }
  if (!player.edit_count) return;
  clip_edit* last = &player.edits[--player.edit_count];
  if (last->kind == EDIT_CUT && player.cut_count) player.cut_count--;
  if (last->kind == EDIT_CROP) {
    player.cropped = last->cropped_before;
    player.crop = last->crop_before;
  }
}

// ---- the window --------------------------------------------------------------
static void clock_text(double seconds, char* out, size_t size) {
  int whole = (int)seconds;
  if (whole >= 3600) snprintf(out, size, "%d:%02d:%02d", whole / 3600, whole / 60 % 60, whole % 60);
  else snprintf(out, size, "%d:%02d", whole / 60, whole % 60);
}
static void seek(double seconds) {
  double length = clip_seconds();
  player.position = seconds < 0 ? 0 : seconds > length ? length : seconds;
}
// A kill: a red target. The death: a skull.
static void draw_kill(ImDrawList* draw, ImVec2 c, float r) {
  ImDrawList_AddCircleFilled(draw, c, r, 0xff1c1c9c, 20);
  ImDrawList_AddCircle(draw, c, r, 0xff5a5aff, 20, 1.5f);
  ImDrawList_AddLine(draw, (ImVec2){c.x - r * .55f, c.y - r * .55f}, (ImVec2){c.x + r * .55f, c.y + r * .55f}, 0xffffffff, 1.6f);
  ImDrawList_AddLine(draw, (ImVec2){c.x - r * .55f, c.y + r * .55f}, (ImVec2){c.x + r * .55f, c.y - r * .55f}, 0xffffffff, 1.6f);
}
static void draw_skull(ImDrawList* draw, ImVec2 c, float r) {
  const ImU32 bone = 0xfff0f0f0, dark = 0xff181818;
  ImDrawList_AddCircleFilled(draw, (ImVec2){c.x, c.y - r * .15f}, r * .85f, bone, 20);
  ImDrawList_AddRectFilled(draw, (ImVec2){c.x - r * .5f, c.y + r * .3f}, (ImVec2){c.x + r * .5f, c.y + r}, bone, r * .2f, 0);
  ImDrawList_AddCircleFilled(draw, (ImVec2){c.x - r * .36f, c.y - r * .1f}, r * .26f, dark, 12);
  ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + r * .36f, c.y - r * .1f}, r * .26f, dark, 12);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x, c.y + r * .12f}, (ImVec2){c.x - r * .13f, c.y + r * .4f}, (ImVec2){c.x + r * .13f, c.y + r * .4f}, dark);
  for (int tooth = -1; tooth <= 1; tooth++)
    ImDrawList_AddLine(draw, (ImVec2){c.x + tooth * r * .25f, c.y + r * .55f}, (ImVec2){c.x + tooth * r * .25f, c.y + r}, dark, 1);
}
// The slider: the part played, what is cut out in red, the moments on a row of their own
// above it, and the handle. Dragging it seeks; a click on a moment puts the clip on it.
// With the scissors on, a click sets CLIP START and the next one CLIP END, and what lies
// between is cut. A click on a cut offers to restore it.
static void timeline(float width) {
  const float icons = 22, bar = 8, radius = 8;
  double length = clip_seconds();
  ImVec2 pos, mouse;
  igGetCursorScreenPos(&pos);
  igGetMousePos(&mouse);
  ImDrawList* draw = igGetWindowDrawList();
  float left = pos.x + radius, right = pos.x + width - radius, span = right - left, bar_y = pos.y + icons + 6;
#define TIME_X(seconds) (left + (length > 0 ? (float)((seconds) / length) : 0) * span)
  // Moments first, so a click on one is theirs and not the bar's.
  int over = -1;
  for (int i = 0; i < player.info.moment_count; i++) {
    const clip_moment* moment = &player.info.moments[i];
    if(!isfinite(moment->seconds)||moment->seconds<0||moment->seconds>length||in_cuts(player.cuts,player.cut_count,moment->seconds,NULL))continue;
    float x = TIME_X(moment->seconds);
    igPushID_Int(i);
    igSetCursorScreenPos((ImVec2){x - radius - 2, pos.y});
    if (igInvisibleButton("##moment", (ImVec2){radius * 2 + 4, icons}, 0)) seek(moment->seconds);
    bool hovered = igIsItemHovered(0);
    igPopID();
    if (hovered) over = i;
    ImVec2 centre = {x, pos.y + icons * .5f};
    ImDrawList_AddLine(draw, (ImVec2){x, pos.y + icons - 2}, (ImVec2){x, bar_y + bar}, moment->kind == CLIP_MOMENT_DEATH ? 0xc0f0f0f0 : 0xc05a5aff, 1.5f);
    if (moment->kind == CLIP_MOMENT_DEATH) draw_skull(draw, centre, hovered ? radius + 2 : radius);
    else draw_kill(draw, centre, hovered ? radius + 1 : radius - 1);
  }
  if (over >= 0) {
    char when[16];
    clock_text(player.info.moments[over].seconds, when, sizeof(when));
    igSetMouseCursor(ImGuiMouseCursor_Hand);
    igSetTooltip(LocalizeText(player.info.moments[over].kind == CLIP_MOMENT_DEATH ? "TEXT_PLAYER_DEATH_AT" : "TEXT_PLAYER_KILL_AT"), when);
  }
  igSetCursorScreenPos((ImVec2){pos.x, bar_y - 6});
  igInvisibleButton("##timeline", (ImVec2){width, bar + 12}, 0);
  double pointed = span > 0 ? (mouse.x - left) / span * length : 0;
  pointed = pointed < 0 ? 0 : pointed > length ? length : pointed;
  bool over_bar = igIsItemHovered(0), held = igIsItemActive();
  // A cut under the mouse is asked about, unless the click is the CLIP END of a cut being made.
  int cut_over = over_bar && player.cut_from < 0 ? cut_at(pointed) : -1;
  if (igIsItemActivated()) {
    player.timeline_held = cut_over >= 0 || player.cutting;
    if (cut_over >= 0) {
      player.cut_asked = cut_over;
      igOpenPopup_Str("##restore_cut", 0);
    } else if (player.cutting) {
      player.playing = false;
      seek(pointed);
      if (player.cut_from < 0) player.cut_from = pointed;
      else {
        cut_add(player.cut_from, pointed);
        player.cut_from = -1;
      }
    }
  }
  if(held&&player.cutting&&player.cut_from>=0&&igIsMouseDragging(ImGuiMouseButton_Left,3))player.cut_dragging=true;
  if(player.cut_dragging&&igIsMouseReleased_Nil(ImGuiMouseButton_Left)){
    cut_add(player.cut_from,pointed);player.cut_from=-1;player.cut_dragging=false;
  }
  if (!held) player.timeline_held = false;
  if (held && !player.timeline_held && span > 0) seek(pointed);
  if (over_bar && !held && over < 0) {
    if (cut_over >= 0) {
      igSetMouseCursor(ImGuiMouseCursor_Hand);
      igSetTooltip("%s", LocalizeText("TEXT_PLAYER_CUT_RESTORE_HINT"));
    } else if (player.cutting) {
      char when[16];
      clock_text(pointed, when, sizeof(when));
      igSetTooltip(LocalizeText(player.cut_from >= 0 ? "TEXT_PLAYER_CUT_SET_END" : "TEXT_PLAYER_CUT_SET_START"), when);
    }
  }
  if (igBeginPopup("##restore_cut", 0)) {
    if (player.cut_asked >= player.cut_count) igCloseCurrentPopup();
    else if (igMenuItem_Bool(LocalizeText("TEXT_PLAYER_CUT_RESTORE"), NULL, false, true)) cut_restore(player.cut_asked);
    igEndPopup();
  }
  float played = TIME_X(player.position);
  ImDrawList_AddRectFilled(draw, (ImVec2){left, bar_y}, (ImVec2){right, bar_y + bar}, 0xff3a3a3a, bar * .5f, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){left, bar_y}, (ImVec2){played, bar_y + bar}, 0xffffa040, bar * .5f, 0);
  // Cut out: red over the bar, brighter under the mouse. A cut being made runs from its
  // CLIP START to where the mouse points on the bar.
  for (int i = 0; i < player.cut_count; i++)
    ImDrawList_AddRectFilled(draw, (ImVec2){TIME_X(player.cuts[i].from), bar_y - 3}, (ImVec2){TIME_X(player.cuts[i].to), bar_y + bar + 3}, i == cut_over ? 0xf03030ff : 0xc02020d0, 2, 0);
  if (player.cut_from >= 0) {
    if (over_bar||player.cut_dragging) {
      float a = TIME_X(fmin(player.cut_from, pointed)), b = TIME_X(fmax(player.cut_from, pointed));
      ImDrawList_AddRectFilled(draw, (ImVec2){a, bar_y - 3}, (ImVec2){b, bar_y + bar + 3}, 0x702020d0, 2, 0);
    }
    ImDrawList_AddLine(draw, (ImVec2){TIME_X(player.cut_from), bar_y - 7}, (ImVec2){TIME_X(player.cut_from), bar_y + bar + 7}, 0xff4040ff, 2);
  }
  ImDrawList_AddCircleFilled(draw, (ImVec2){played, bar_y + bar * .5f}, held || over_bar ? radius : radius - 2, 0xffffffff, 20);
#undef TIME_X
  igSetCursorScreenPos((ImVec2){pos.x, bar_y + bar + 10});
  igDummy((ImVec2){width, 0});
}

// The buttons' pictures, drawn: the icon font has none of them. c is the middle, r half the height to fill.
typedef void (*icon_draw)(ImDrawList* draw, ImVec2 c, float r, ImU32 color);
static void icon_play(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x - r * .7f, c.y - r}, (ImVec2){c.x - r * .7f, c.y + r}, (ImVec2){c.x + r, c.y}, color);
}
static void icon_pause(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImDrawList_AddRectFilled(draw, (ImVec2){c.x - r, c.y - r}, (ImVec2){c.x - r * .3f, c.y + r}, color, 0, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){c.x + r * .3f, c.y - r}, (ImVec2){c.x + r, c.y + r}, color, 0, 0);
}
// Two triangles: playing on, forward or in reverse.
static void icon_forward(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x - r, c.y - r * .8f}, (ImVec2){c.x - r, c.y + r * .8f}, (ImVec2){c.x, c.y}, color);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x, c.y - r * .8f}, (ImVec2){c.x, c.y + r * .8f}, (ImVec2){c.x + r, c.y}, color);
}
static void icon_reverse(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x + r, c.y - r * .8f}, (ImVec2){c.x + r, c.y + r * .8f}, (ImVec2){c.x, c.y}, color);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x, c.y - r * .8f}, (ImVec2){c.x, c.y + r * .8f}, (ImVec2){c.x - r, c.y}, color);
}
// Scissors: two rings below, the blades crossing above them.
static void icon_scissors(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImDrawList_AddCircle(draw, (ImVec2){c.x - r * .55f, c.y + r * .6f}, r * .34f, color, 12, 1.6f);
  ImDrawList_AddCircle(draw, (ImVec2){c.x + r * .55f, c.y + r * .6f}, r * .34f, color, 12, 1.6f);
  ImDrawList_AddLine(draw, (ImVec2){c.x - r * .38f, c.y + r * .32f}, (ImVec2){c.x + r * .6f, c.y - r}, color, 1.8f);
  ImDrawList_AddLine(draw, (ImVec2){c.x + r * .38f, c.y + r * .32f}, (ImVec2){c.x - r * .6f, c.y - r}, color, 1.8f);
}
// The crop mark: two corners that overlap into a frame.
static void icon_crop(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  float a = r * .55f;
  ImDrawList_AddLine(draw, (ImVec2){c.x - a, c.y - r}, (ImVec2){c.x - a, c.y + a}, color, 1.8f);
  ImDrawList_AddLine(draw, (ImVec2){c.x - a, c.y + a}, (ImVec2){c.x + r, c.y + a}, color, 1.8f);
  ImDrawList_AddLine(draw, (ImVec2){c.x - r, c.y - a}, (ImVec2){c.x + a, c.y - a}, color, 1.8f);
  ImDrawList_AddLine(draw, (ImVec2){c.x + a, c.y - a}, (ImVec2){c.x + a, c.y + r}, color, 1.8f);
}
// Undo: most of a circle, with an arrow head where it ends.
static void icon_undo(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImDrawList_PathArcTo(draw, c, r * .7f, -2.6f, 1.6f, 16);
  ImDrawList_PathStroke(draw, color, 0, 1.8f);
  ImVec2 tip = {c.x + cosf(-2.6f) * r * .7f, c.y + sinf(-2.6f) * r * .7f};
  ImDrawList_AddTriangleFilled(draw, (ImVec2){tip.x - r * .45f, tip.y + r * .05f}, (ImVec2){tip.x + r * .25f, tip.y - r * .5f}, (ImVec2){tip.x + r * .3f, tip.y + r * .35f}, color);
}
// The video player of Windows: an orange disc on blue, with the play triangle.
static void icon_media_player(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  (void)color;
  ImDrawList_AddRectFilled(draw, (ImVec2){c.x - r, c.y - r}, (ImVec2){c.x + r, c.y + r}, 0xffd08a28, r * .35f, 0);
  ImDrawList_AddCircleFilled(draw, c, r * .78f, 0xff2a8cf5, 24);
  ImDrawList_AddCircle(draw, c, r * .78f, 0xffffffff, 24, 1);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x - r * .26f, c.y - r * .42f}, (ImVec2){c.x - r * .26f, c.y + r * .42f}, (ImVec2){c.x + r * .46f, c.y}, 0xffffffff);
}
// A loudspeaker; crossed out when the sound is off.
static void speaker(ImDrawList* draw, ImVec2 c, float r, ImU32 color, bool off);
static void icon_speaker(ImDrawList* draw, ImVec2 c, float r, ImU32 color) { speaker(draw, c, r, color, sound_muted); }
static void icon_track_on(ImDrawList* draw, ImVec2 c, float r, ImU32 color) { speaker(draw, c, r, color, false); }
static void icon_track_off(ImDrawList* draw, ImVec2 c, float r, ImU32 color) { speaker(draw, c, r, color, true); }
// Remove: a cross.
static void icon_remove(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImDrawList_AddLine(draw, (ImVec2){c.x - r * .7f, c.y - r * .7f}, (ImVec2){c.x + r * .7f, c.y + r * .7f}, color, 1.8f);
  ImDrawList_AddLine(draw, (ImVec2){c.x - r * .7f, c.y + r * .7f}, (ImVec2){c.x + r * .7f, c.y - r * .7f}, color, 1.8f);
}
// Music: two notes joined by a beam, and a small plus for adding.
static void icon_music(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImVec2 left = {c.x - r * .55f, c.y + r * .6f}, right = {c.x + r * .45f, c.y + r * .4f};
  ImDrawList_AddCircleFilled(draw, left, r * .3f, color, 12);
  ImDrawList_AddCircleFilled(draw, right, r * .3f, color, 12);
  ImDrawList_AddLine(draw, (ImVec2){left.x + r * .25f, left.y}, (ImVec2){left.x + r * .25f, c.y - r * .7f}, color, 1.8f);
  ImDrawList_AddLine(draw, (ImVec2){right.x + r * .25f, right.y}, (ImVec2){right.x + r * .25f, c.y - r * .9f}, color, 1.8f);
  ImDrawList_AddLine(draw, (ImVec2){left.x + r * .25f, c.y - r * .7f}, (ImVec2){right.x + r * .25f, c.y - r * .9f}, color, 3);
}
// Convert: a sheet of film, and an arrow leaving it for another.
static void icon_convert(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  ImDrawList_AddRect(draw, (ImVec2){c.x - r, c.y - r * .75f}, (ImVec2){c.x - r * .1f, c.y + r * .75f}, color, 2, 0, 1.8f);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x - r * .75f, c.y - r * .3f}, (ImVec2){c.x - r * .75f, c.y + r * .3f}, (ImVec2){c.x - r * .35f, c.y}, color);
  ImDrawList_AddLine(draw, (ImVec2){c.x + r * .1f, c.y}, (ImVec2){c.x + r * .8f, c.y}, color, 1.8f);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x + r * .55f, c.y - r * .45f}, (ImVec2){c.x + r * .55f, c.y + r * .45f}, (ImVec2){c.x + r, c.y}, color);
}
static void speaker(ImDrawList* draw, ImVec2 c, float r, ImU32 color, bool off) {
  ImDrawList_AddRectFilled(draw, (ImVec2){c.x - r, c.y - r * .35f}, (ImVec2){c.x - r * .45f, c.y + r * .35f}, color, 0, 0);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x - r * .5f, c.y}, (ImVec2){c.x + r * .1f, c.y - r * .85f}, (ImVec2){c.x + r * .1f, c.y + r * .85f}, color);
  if (off) {
    ImDrawList_AddLine(draw, (ImVec2){c.x + r * .35f, c.y - r * .45f}, (ImVec2){c.x + r, c.y + r * .45f}, 0xff5a5aff, 1.8f);
    ImDrawList_AddLine(draw, (ImVec2){c.x + r * .35f, c.y + r * .45f}, (ImVec2){c.x + r, c.y - r * .45f}, 0xff5a5aff, 1.8f);
  } else {
    ImDrawList_PathArcTo(draw, c, r * .55f, -.8f, .8f, 8);
    ImDrawList_PathStroke(draw, color, 0, 1.6f);
    ImDrawList_PathArcTo(draw, c, r * .95f, -.8f, .8f, 10);
    ImDrawList_PathStroke(draw, color, 0, 1.6f);
  }
}
static void icon_save_music(ImDrawList* draw,ImVec2 c,float r,ImU32 color){
 icon_music(draw,(ImVec2){c.x-r*.3f,c.y},r*.75f,color);float x=c.x+r*.8f;ImDrawList_AddLine(draw,(ImVec2){x,c.y-r*.5f},(ImVec2){x,c.y+r*.7f},color,1.7f);ImDrawList_AddTriangleFilled(draw,(ImVec2){x-r*.4f,c.y+r*.3f},(ImVec2){x+r*.4f,c.y+r*.3f},(ImVec2){x,c.y+r*.9f},color);
}
// A square button with one of them; lit while what it stands for is on.
static bool icon_button(const char* id, float side, icon_draw icon, float fill, bool lit) {
  ImVec4 tint={.22f,.48f,.68f,1};
  if(icon==icon_play||icon==icon_pause)tint=(ImVec4){.16f,.58f,.32f,1};
  else if(icon==icon_scissors||icon==icon_crop)tint=(ImVec4){.75f,.39f,.14f,1};
  else if(icon==icon_music||icon==icon_save_music)tint=(ImVec4){.47f,.30f,.69f,1};
  else if(icon==icon_remove)tint=(ImVec4){.65f,.21f,.25f,1};
  if(lit){tint.x=fminf(1,tint.x+.18f);tint.y=fminf(1,tint.y+.18f);tint.z=fminf(1,tint.z+.18f);}
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){tint.x*.65f,tint.y*.65f,tint.z*.65f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,tint);igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){tint.x*.8f,tint.y*.8f,tint.z*.8f,1});
  bool pressed = igButton(id, (ImVec2){side, side});igPopStyleColor(3);
  ImVec2 min, max;
  igGetItemRectMin(&min);
  igGetItemRectMax(&max);
  icon(igGetWindowDrawList(), (ImVec2){(min.x + max.x) * .5f, (min.y + max.y) * .5f}, side * fill, igGetColorU32_Col(ImGuiCol_Text, 1));
  return pressed;
}
// The Moment buttons: a pill with a glow, the target on the side it leads to. Compact (a narrow window): the target
// alone, its text a tooltip.
static float moment_width(const char* text, bool compact) {
  ImVec2 size;
  igCalcTextSize(&size, text, NULL, true, -1);
  float height = igGetFrameHeight(), icon = height * .5f;
  return compact ? icon + height * .9f : size.x + icon + height * .9f + 8;
}
static bool moment_button(const char* id, const char* text, bool next, bool enabled, bool compact) {
  float height=igGetFrameHeight(),width=moment_width(text,compact);igBeginDisabled(!enabled);
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.38f,.19f,.20f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.65f,.28f,.28f,1});
  bool pressed=igButton(id,(ImVec2){width,height});bool hovered=igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);igPopStyleColor(2);
  ImVec2 min,max,size;igGetItemRectMin(&min);igGetItemRectMax(&max);igCalcTextSize(&size,text,NULL,true,-1);ImDrawList* draw=igGetWindowDrawList();float icon=height*.5f;
  ImU32 color=igGetColorU32_Col(ImGuiCol_Text,1);ImVec2 center={next?max.x-height*.6f:min.x+height*.6f,(min.y+max.y)*.5f};
  if(compact)center.x=(min.x+max.x)*.5f;
  if(next)icon_forward(draw,center,icon*.5f,color);else icon_reverse(draw,center,icon*.5f,color);
  if(!compact)ImDrawList_AddText_Vec2(draw,(ImVec2){next?min.x+height*.45f:min.x+height*.45f+icon+8,min.y+(height-size.y)*.5f},color,text,igFindRenderedTextEnd(text,NULL));
  igEndDisabled();if(hovered)igSetTooltip("%s",text);return pressed&&enabled;
}
// The moment before or after where the clip is; -1 when there is none.
static int moment_beside(bool after) {
  int found = -1;
  for (int i = 0; i < player.info.moment_count; i++) {
    float at = player.info.moments[i].seconds;
    if(!isfinite(at)||at<0||at>clip_seconds()||in_cuts(player.cuts,player.cut_count,at,NULL))continue;
    if (after ? at > player.position + .05 && (found < 0 || at < player.info.moments[found].seconds)
              : at < player.position - .05 && (found < 0 || at > player.info.moments[found].seconds))
      found = i;
  }
  return found;
}
// Plays on in a direction; from the end it runs into, it starts over.
static void play(int direction) {
  double length = clip_seconds();
  if (direction > 0 && player.position >= length - .001) player.position = 0;
  if (direction < 0 && player.position <= .001) player.position = length;
  player.direction = direction;
  player.playing = true;
}
static void toggle(void) {
  if (player.playing) player.playing = false;
  else play(player.direction);
}

// The picture. Cropped, it shows the part kept; while the crop is being chosen, the whole of it with
// the rest darkened, and a drag draws the frame anew.
// ---- the sound under the picture ----------------------------------------------------
#define TRACK_HEIGHT 26.f
#define TRACK_GAP 3.f
// How many rows there are: the clip's own sound, when it has any, and each music track.
static int sound_rows(void) { return (player.info.audio_rate ? 1 : 0) + player.track_count; }
// How loud the clip's own sound is along its length: a short stretch is listened to at each point.
static void peaks_make(void) {
  player.peaks_made = true;
  memset(player.peaks, 0, sizeof(player.peaks));
  FILE* f = player.info.audio_rate ? fopen(player.path, "rb") : NULL;
  if (!f) return;
  enum { STRETCH = 768 };
  int16_t stretch[STRETCH * 2];
  uint64_t total = (uint64_t)(clip_seconds() * player.info.audio_rate);
  for (int i = 0; i < SOUND_PEAKS; i++) {
    size_t got = clip_audio_read(f, &player.info, total * (uint64_t)i / SOUND_PEAKS, STRETCH, stretch);
    int most = 0;
    for (size_t k = 0; k < got * 2; k++) {
      int loud = abs(stretch[k]);
      if (loud > most) most = loud;
    }
    player.peaks[i] = most / 32768.f;
  }
  fclose(f);
}
// ---- the music used before ---------------------------------------------------------
// Every sound file that was added as a track is remembered (in app/res/user/music-tracks.cfg, a line
// each: how often it was used, when last, and where it is), so that it can be added again from the
// music browser without looking for it. The list is kept in the order last used.
#define HISTORY_MOST 60
#define HISTORY_FILE "app/res/user/music-tracks.cfg"
typedef struct music_used {
  char path[780];  // UTF-8
  int uses;
  long long last;
  bool missing;    // looked for when the browser opens
} music_used;
static music_used history[HISTORY_MOST];
static int history_count;
static bool history_read;
static void history_load(void) {
  if (history_read) return;
  history_read = true;
  FILE* f = fopen(HISTORY_FILE, "rb");
  if (!f) return;
  char line[1024];
  while (history_count < HISTORY_MOST && fgets(line, sizeof(line), f)) {
    music_used* used = &history[history_count];
    int at = 0;
    if (sscanf(line, "%d\t%lld\t%n", &used->uses, &used->last, &at) < 2 || !at) continue;
    size_t length = strcspn(line + at, "\r\n");
    if (!length || length >= sizeof(used->path)) continue;
    memcpy(used->path, line + at, length);
    used->path[length] = 0;
    used->missing = false;
    if (used->uses < 1) used->uses = 1;
    history_count++;
  }
  fclose(f);
}
static void history_save(void) {
  FILE* f = fopen(HISTORY_FILE, "wb");
  if (!f) return;
  for (int i = 0; i < history_count; i++) fprintf(f, "%d\t%lld\t%s\n", history[i].uses, history[i].last, history[i].path);
  fclose(f);
}
static void history_forget(int index) {
  for (int i = index; i + 1 < history_count; i++) history[i] = history[i + 1];
  history_count--;
  history_save();
}
// A file was added as a track: it goes to the top of the list, counted once more.
static void history_use(const char* path) {
  history_load();
  music_used used = {.uses = 0};
  for (int i = 0; i < history_count; i++)
    if (!strcmp(history[i].path, path)) {
      used = history[i];
      for (int k = i; k + 1 < history_count; k++) history[k] = history[k + 1];
      history_count--;
      break;
    }
  if (strlen(path) >= sizeof(used.path)) return;
  strcpy(used.path, path);
  used.uses++;
  used.last = (long long)time(NULL);
  used.missing = false;
  if (history_count == HISTORY_MOST) history_count--;  // the one used longest ago makes room
  for (int i = history_count; i > 0; i--) history[i] = history[i - 1];
  history[0] = used;
  history_count++;
  history_save();
}
// The most used: the three used most often, of those used more than once. They carry a star.
static bool history_starred(int index) {
  if (history[index].uses < 2) return false;
  int more = 0;
  for (int i = 0; i < history_count; i++)
    if (history[i].uses > history[index].uses || (history[i].uses == history[index].uses && i < index)) more++;
  return more < 3;
}

// A sound file taken in as a track, from its start. path: UTF-8. False when it cannot be read as sound.
static bool music_take(const char* path) {
#ifdef _WIN32
  if (player.track_count >= MAX_TRACKS) return false;
  wchar_t wide[1024];
  if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024)) return false;
  music_track* track = &player.tracks[player.track_count];
  memset(track, 0, sizeof(*track));
  track->volume = 1;
  track->samples = clip_music_load(wide, mix_rate(), &track->frames);
  if (!track->samples) {
    snprintf(player.notice, sizeof(player.notice), "%s", LocalizeText("TEXT_PLAYER_MUSIC_FAILED"));
    player.notice_error = true;
    player.notice_until = igGetTime() + 6;
    return false;
  }
  // Named after its file, without the folders and the ending.
  const char* name = strrchr(path, '\\');const char* slash=strrchr(path,'/');if(slash&&(!name||slash>name))name=slash;
  snprintf(track->name, sizeof(track->name), "%s", name ? name + 1 : path);
  char* dot = strrchr(track->name, '.');
  if (dot && dot != track->name) *dot = 0;
  player.track_count++;
  history_use(path);
  // What is playing starts again, with the music in it.
  sound_stop();
  return true;
#else
  (void)path;
  return false;
#endif
}
// Browse Local Files: asks for a sound file with Windows' own dialog, and takes it in.
static void music_browse_mode(bool library) {
#ifdef _WIN32
  if (!library && player.track_count >= MAX_TRACKS) return;
  wchar_t filter[400] = {0}, chosen[1024] = {0}, kind[160], all[160], title[160], folder[MAX_PATH] = {0};
  LocalizeNativeText("TEXT_PLAYER_MUSIC_FILES", kind, 160);
  LocalizeNativeText("TEXT_ALL_FILE_TYPE", all, 160);
  LocalizeNativeText("TEXT_PLAYER_MUSIC_TITLE", title, 160);
  static const wchar_t pattern[] = L"*.mp3;*.wav;*.m4a;*.aac;*.wma;*.flac;*.mp4";
  size_t at = 0;
  wcscpy(filter + at, kind);
  at += wcslen(kind) + 1;
  wcscpy(filter + at, pattern);
  at += wcslen(pattern) + 1;
  wcscpy(filter + at, all);
  at += wcslen(all) + 1;
  wcscpy(filter + at, L"*.*");
  OPENFILENAMEW dialog = {0};
  dialog.lStructSize = sizeof(dialog);
  dialog.lpstrFile = chosen;
  dialog.nMaxFile = 1000;
  dialog.lpstrFilter = filter;
  dialog.lpstrTitle = title;
  if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_MYMUSIC, NULL, SHGFP_TYPE_CURRENT, folder)) && folder[0]) dialog.lpstrInitialDir = folder;
  dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
  if (!native_open_file(&dialog)) return;
  char path[780];
  if (WideCharToMultiByte(CP_UTF8, 0, chosen, -1, path, sizeof(path), NULL, NULL) > 0){if(library)history_use(path);else music_take(path);}
#endif
}
static void music_browse(void){music_browse_mode(false);}
// A star with five points.
static void draw_star(ImDrawList* draw, ImVec2 c, float r, ImU32 color) {
  for (int i = 0; i < 10; i++) {
    float angle = -1.5708f + i * .62832f, reach = i & 1 ? r * .42f : r;
    ImDrawList_PathLineTo(draw, (ImVec2){c.x + cosf(angle) * reach, c.y + sinf(angle) * reach});
  }
  ImDrawList_PathFillConcave(draw, color);
}
// The music browser, opened by the note button: the files used before, last used first and the most used
// with a star; a click adds one as a track. Below them, Browse Local Files.
static void music_browser(void) {
  igSetNextWindowSize((ImVec2){460, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##music_browser", 0)) return;
  if (igIsWindowAppearing()) {
    history_load();
#ifdef _WIN32
    for (int i = 0; i < history_count; i++) {
      wchar_t wide[1024];
      history[i].missing = !MultiByteToWideChar(CP_UTF8, 0, history[i].path, -1, wide, 1024) || GetFileAttributesW(wide) == INVALID_FILE_ATTRIBUTES;
    }
#endif
  }
  igTextColored((ImVec4){.6f, .8f, 1, 1}, "%s", LocalizeText("TEXT_PLAYER_MUSIC_TITLE"));
  igTextDisabled("%s", LocalizeText(history_count ? "TEXT_PLAYER_MUSIC_RECENT" : "TEXT_PLAYER_MUSIC_NONE"));
  static clip_saved_song songs[256];static int song_count;static bool saved_tab;
  static unsigned library_seen;bool library_okay;
  if(igIsWindowAppearing()||clip_saved_music_result(&library_seen,&library_okay))song_count=clip_saved_music_list(songs,256);
  if(igBeginTabBar("##music_tabs",0)){
    if(igBeginTabItem(LocalizeLabel("TEXT_PLAYER_MUSIC_FAVORITES"),NULL,0)){saved_tab=false;igEndTabItem();}
    if(igBeginTabItem(LocalizeLabel("TEXT_PLAYER_SAVED_MUSIC"),NULL,0)){if(!saved_tab)song_count=clip_saved_music_list(songs,256);saved_tab=true;igEndTabItem();}igEndTabBar();}
  int forget = -1, take = -1;
  if(saved_tab){
    igBeginChild_Str("##saved_music",(ImVec2){0,240},ImGuiChildFlags_Borders,0);
    if(!song_count)igTextDisabled("%s",LocalizeText("TEXT_PLAYER_SAVED_MUSIC_EMPTY"));
    for(int i=0;i<song_count;i++){igPushID_Int(i);if(igSelectable_Bool(songs[i].name,false,0,(ImVec2){0,igGetFrameHeight()})){if(music_take(songs[i].path))snprintf(player.tracks[player.track_count-1].name,sizeof(player.tracks[0].name),"%s",songs[i].name);igCloseCurrentPopup();}igPopID();}igEndChild();
  }else if (history_count) {
    float line = igGetFrameHeight(), list = fminf(history_count, 9) * (line + igGetStyle()->ItemSpacing.y) + 6;
    igBeginChild_Str("##music_used", (ImVec2){0, list}, ImGuiChildFlags_Borders, 0);
    ImDrawList* draw = igGetWindowDrawList();
    for (int i = 0; i < history_count; i++) {
      music_used* used = &history[i];
      const char* name = strrchr(used->path, '\\');const char* slash=strrchr(used->path,'/');if(slash&&(!name||slash>name))name=slash;
      name = name ? name + 1 : used->path;
      igPushID_Int(i);
      ImVec2 at, room;
      igGetCursorScreenPos(&at);
      igGetContentRegionAvail(&room);
      // The row: room for the star on the left, the name, and on the right the cross that forgets it.
      igBeginDisabled(used->missing);
      if (igSelectable_Bool("##use", false, 0, (ImVec2){room.x - line - 4, line})) take = i;
      igEndDisabled();
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (used->missing) igSetTooltip("%s\n%s", used->path, LocalizeText("TEXT_PLAYER_MUSIC_MISSING"));
        else igSetTooltip(LocalizeText("TEXT_PLAYER_MUSIC_USED"), used->path, used->uses);
      }
      if (history_starred(i)) draw_star(draw, (ImVec2){at.x + 10, at.y + line * .5f}, 7, 0xff30c8ff);
      igPushClipRect((ImVec2){at.x + 24, at.y}, (ImVec2){at.x + room.x - line - 8, at.y + line}, true);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 24, at.y + (line - igGetFontSize()) * .5f}, igGetColorU32_Col(used->missing ? ImGuiCol_TextDisabled : ImGuiCol_Text, 1), name, NULL);
      igPopClipRect();
      igSameLine(room.x - line, -1);
      if (icon_button("##forget", line, icon_remove, .2f, false)) forget = i;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_MUSIC_FORGET"));
      igPopID();
    }
    igEndChild();
  }
  if (igButton(LocalizeLabel("TEXT_PLAYER_MUSIC_BROWSE"), (ImVec2){-1, 0})) {
    igCloseCurrentPopup();
    music_browse();
  }
  if (take >= 0) {
    char path[780];
    snprintf(path, sizeof(path), "%s", history[take].path);
    igCloseCurrentPopup();
    music_take(path);
  }
  if (forget >= 0) history_forget(forget);
  igEndPopup();
}
#include "music_library.inc"

// The rows of sound, as wide as the timeline above them and on the same scale: the clip's own sound
// first, then the music. Each shows how loud it is along the clip, with a loudspeaker that mutes it; a
// music track is dragged sideways to choose the part of it that plays, and has a cross that removes it.
static void sound_rows_draw(float left, float width) {
  double length = clip_seconds();
  if (length <= 0 || !sound_rows()) return;
  if (!player.peaks_made) peaks_make();
  static const ImU32 colors[MAX_TRACKS] = {0xff6ad08a, 0xffe0a060, 0xffc080e0, 0xff60d0e0, 0xff8090f0};
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 start;
  igGetCursorScreenPos(&start);
  int rate = mix_rate(), remove = -1;
  float y = start.y;
  for (int row = player.info.audio_rate ? -1 : 0; row < player.track_count; row++, y += TRACK_HEIGHT + TRACK_GAP) {
    music_track* track = row >= 0 ? &player.tracks[row] : NULL;
    bool muted = track ? track->muted : player.original_muted;
    // On the right: how loud the row is, and for music the cross that removes it.
    const float slider = 84;
    float side = TRACK_HEIGHT, wave_left = left + side + 4, wave_right = left + width - slider - 4 - (track ? side + 4 : 0), wave = wave_right - wave_left;
    float* volume = track ? &track->volume : &player.original_volume;
    float middle = y + TRACK_HEIGHT * .5f, half = TRACK_HEIGHT * .5f - 3;
    ImDrawList_AddRectFilled(draw, (ImVec2){wave_left, y}, (ImVec2){wave_right, y + TRACK_HEIGHT}, 0xff1c1a18, 4, 0);
    ImU32 color = muted ? 0xff5c5c5c : track ? colors[row] : 0xff40c8ff;
    // A thin bar every other pixel: how loud that moment is, the quiet ones drawn up a little so they show.
    int columns = (int)(wave / 2);
    for (int c = 0; c < columns; c++) {
      float loud;
      if (!track) {
        loud = player.peaks[(int)((c + .5f) / columns * SOUND_PEAKS)];
      } else {
        // The music at this moment of the clip: where the clip is cut, the music goes on.
        double seconds = (c + .5) / columns * length, out = seconds - cut_before(player.cuts, player.cut_count, seconds);
        int64_t first = (int64_t)((track->offset + out) * rate), span = (int64_t)(length / columns * rate), stride = span / 20 + 1;
        int most = 0;
        for (int64_t k = first; k < first + span; k += stride)
          if (k >= 0 && (uint64_t)k < track->frames) {
            int here = abs(track->samples[k * 2]);
            if (here > most) most = here;
          }
        loud = most / 32768.f;
      }
      // Drawn as loud as the row is set to.
      loud = fminf(1, loud * *volume);
      float reach = fmaxf(.5f, sqrtf(loud) * half), x = wave_left + c * 2 + 1;
      ImDrawList_AddLine(draw, (ImVec2){x, middle - reach}, (ImVec2){x, middle + reach}, color, 1.2f);
    }
    // What is cut out of the clip is darkened; the clip's place is a line down the row.
    for (int i = 0; i < player.cut_count; i++)
      ImDrawList_AddRectFilled(draw, (ImVec2){wave_left + (float)(player.cuts[i].from / length) * wave, y}, (ImVec2){wave_left + (float)(player.cuts[i].to / length) * wave, y + TRACK_HEIGHT}, 0xa0000000, 0, 0);
    float head = wave_left + (float)(player.position / length) * wave;
    ImDrawList_AddLine(draw, (ImVec2){head, y}, (ImVec2){head, y + TRACK_HEIGHT}, 0xffffffff, 1);
    igPushID_Int(row + 100);
    igSetCursorScreenPos((ImVec2){left, y});
    if (icon_button("##track_mute", side, muted ? icon_track_off : icon_track_on, .26f, false)) {
      if (track) track->muted = !track->muted;
      else player.original_muted = !player.original_muted;
      sound_stop();
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(muted ? "TEXT_PLAYER_TRACK_UNMUTE" : track ? "TEXT_PLAYER_TRACK_MUTE" : "TEXT_PLAYER_TRACK_MUTE_ORIGINAL"));
    if (track) {
      // Dragged sideways, the music slides under the clip: to the right brings an earlier part of it.
      igSetCursorScreenPos((ImVec2){wave_left, y});
      igInvisibleButton("##slide", (ImVec2){wave, TRACK_HEIGHT}, 0);
      if (igIsItemActive()) {
        float moved = igGetIO_Nil()->MouseDelta.x;
        if (moved != 0) {
          track->offset -= moved / wave * length;
          music_clamp(track);
        }
      }
      // Heard from where it now is once it is let go.
      if (igIsItemDeactivated()) sound_stop();
      if (igIsItemHovered(0) || igIsItemActive()) {
        igSetMouseCursor(ImGuiMouseCursor_ResizeEW);
        char from[16];
        clock_text(fabs(track->offset), from, sizeof(from));
        igSetTooltip(LocalizeText(track->offset < 0 ? "TEXT_PLAYER_TRACK_SLIDE_LATE" : "TEXT_PLAYER_TRACK_SLIDE"), track->name, from);
      }
      igSetCursorScreenPos((ImVec2){wave_right + 4 + slider + 4, y});
      if (icon_button("##track_remove", side, icon_remove, .2f, false)) remove = row;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_TRACK_REMOVE"));
    }
    // How loud: what plays and what is saved. A right click puts it back to 100%.
    igSetCursorScreenPos((ImVec2){wave_right + 4, y + (TRACK_HEIGHT - igGetFrameHeight()) * .5f});
    igSetNextItemWidth(slider);
    int percent = (int)(*volume * 100 + .5f);
    if (igSliderInt("##track_volume", &percent, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp)) *volume = percent / 100.f;
    if (igIsItemClicked(ImGuiMouseButton_Right)) *volume = 1;
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_TRACK_VOLUME"));
    igPopID();
  }
  if (remove >= 0) {
    sound_stop();
    free(player.tracks[remove].samples);
    for (int i = remove; i + 1 < player.track_count; i++) player.tracks[i] = player.tracks[i + 1];
    memset(&player.tracks[--player.track_count], 0, sizeof(music_track));
  }
  igSetCursorScreenPos((ImVec2){left, y});
  igDummy((ImVec2){width, 0});
}

static void picture(ImVec2 pos, ImVec2 size, bool busy) {
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 end = {pos.x + size.x, pos.y + size.y};
  igSetCursorScreenPos(pos);
  bool pressed = igInvisibleButton("##picture", size, 0);
  ImDrawList_AddRectFilled(draw, pos, end, 0xff000000, 0, 0);
  float aspect = (float)player.info.width / (float)player.info.height;
  ImVec2 uv0 = {0, 0}, uv1 = {1, 1};
  if (player.cropped && !player.cropping) {
    uv0 = (ImVec2){player.crop.x0, player.crop.y0};
    uv1 = (ImVec2){player.crop.x1, player.crop.y1};
    aspect *= (uv1.x - uv0.x) / (uv1.y - uv0.y);
  }
  // As large as fits, in the middle.
  ImVec2 shown = {fminf(size.x, size.y * aspect), 0};
  shown.y = shown.x / aspect;
  ImVec2 from = {pos.x + (size.x - shown.x) * .5f, pos.y + (size.y - shown.y) * .5f}, to = {from.x + shown.x, from.y + shown.y};
  if (image_set && image_filled) ImDrawList_AddImage(draw, (ImTextureRef){._TexID = (ImTextureID)(uintptr_t)image_set}, from, to, uv0, uv1, 0xffffffff);
  if (player.failed) {
    const char* text = LocalizeText("TEXT_PLAYER_FAILED");
    ImVec2 text_size;
    igCalcTextSize(&text_size, text, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){(pos.x + end.x - text_size.x) * .5f, (pos.y + end.y - text_size.y) * .5f}, 0xffffffff, text, NULL);
  }
  if (busy) return;
  if (!player.cropping) {
    if (pressed) toggle();
    return;
  }
  ImVec2 mouse;
  igGetMousePos(&mouse);
#define UNIT_X(value) fminf(1, fmaxf(0, ((value) - from.x) / shown.x))
#define UNIT_Y(value) fminf(1, fmaxf(0, ((value) - from.y) / shown.y))
  if (igIsItemActivated()) {
    player.crop_dragging = true;
    player.crop_anchor = (ImVec2){UNIT_X(mouse.x), UNIT_Y(mouse.y)};
    if (player.edit_count < (int)(sizeof(player.edits) / sizeof(player.edits[0])))
      player.edits[player.edit_count++] = (clip_edit){.kind = EDIT_CROP, .crop_before = player.crop, .cropped_before = player.cropped};
  }
  if (player.crop_dragging) {
    float x = UNIT_X(mouse.x), y = UNIT_Y(mouse.y);
    player.crop = (clip_crop){fminf(x, player.crop_anchor.x), fminf(y, player.crop_anchor.y), fmaxf(x, player.crop_anchor.x), fmaxf(y, player.crop_anchor.y)};
    player.cropped = true;
    if (!igIsItemActive()) {
      player.crop_dragging = false;
      // Too small to be meant: taken back.
      if (player.crop.x1 - player.crop.x0 < .08f || player.crop.y1 - player.crop.y0 < .08f) undo();
    }
  }
#undef UNIT_X
#undef UNIT_Y
  if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_ResizeAll);
  if (player.cropped) {
    ImVec2 a = {from.x + player.crop.x0 * shown.x, from.y + player.crop.y0 * shown.y}, b = {from.x + player.crop.x1 * shown.x, from.y + player.crop.y1 * shown.y};
    const ImU32 shade = 0xa0000000;
    ImDrawList_AddRectFilled(draw, from, (ImVec2){to.x, a.y}, shade, 0, 0);
    ImDrawList_AddRectFilled(draw, (ImVec2){from.x, b.y}, to, shade, 0, 0);
    ImDrawList_AddRectFilled(draw, (ImVec2){from.x, a.y}, (ImVec2){a.x, b.y}, shade, 0, 0);
    ImDrawList_AddRectFilled(draw, (ImVec2){b.x, a.y}, (ImVec2){to.x, b.y}, shade, 0, 0);
    ImDrawList_AddRect(draw, a, b, 0xffffffff, 0, 0, 1.5f);
    // Thirds, as a camera shows them.
    for (int third = 1; third <= 2; third++) {
      ImDrawList_AddLine(draw, (ImVec2){a.x + (b.x - a.x) * third / 3, a.y}, (ImVec2){a.x + (b.x - a.x) * third / 3, b.y}, 0x50ffffff, 1);
      ImDrawList_AddLine(draw, (ImVec2){a.x, a.y + (b.y - a.y) * third / 3}, (ImVec2){b.x, a.y + (b.y - a.y) * third / 3}, 0x50ffffff, 1);
    }
  } else {
    const char* hint = LocalizeText("TEXT_PLAYER_CROP_HINT");
    ImVec2 hint_size;
    igCalcTextSize(&hint_size, hint, NULL, false, -1);
    ImVec2 at = {(from.x + to.x - hint_size.x) * .5f, to.y - hint_size.y - 14};
    ImDrawList_AddRectFilled(draw, (ImVec2){at.x - 8, at.y - 4}, (ImVec2){at.x + hint_size.x + 8, at.y + hint_size.y + 4}, 0xb0000000, 6, 0);
    ImDrawList_AddText_Vec2(draw, at, 0xffffffff, hint, NULL);
  }
}

void clip_player_window(int owner) {
  if (!player.open || player.owner != owner) return;
  char title[200];
  snprintf(title, sizeof(title), "%s###clip_player", player.title[0] ? player.title : LocalizeText("TEXT_PLAYER_TITLE"));
  if (player.appearing) {
    player.appearing = false;
    igOpenPopup_Str("###clip_player", 0);
  }
  // As large as the screen allows for the clip's shape, with room for the controls.
  ImGuiViewport* viewport = igGetMainViewport();
  ImGuiStyle* style = igGetStyle();
  const float margin = 10, big = igGetFrameHeight() * 1.5f, small = igGetFrameHeight() * 1.2f;
  float aspect = (float)player.info.width / (float)player.info.height, controls = 46 + big + small + style->ItemSpacing.y * 3 + margin;
  // The rows of sound take their room from the picture.
  controls += player.info.moment_count ? small+style->ItemSpacing.y : 0;
  controls += sound_rows() * (TRACK_HEIGHT + TRACK_GAP) + (sound_rows() ? style->ItemSpacing.y : 0);
  float width = fminf(viewport->Size.x * .8f, (viewport->Size.y * .85f - controls) * aspect);
  if (width < 620) width = 620;
  igSetNextWindowPos((ImVec2){viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){width + 16, width / aspect + controls + 40}, ImGuiCond_Appearing);
  bool open = true;
  igPushStyleVar_Float(ImGuiStyleVar_PopupRounding,10);igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,6);
  igPushStyleColor_Vec4(ImGuiCol_PopupBg,(ImVec4){.075f,.095f,.12f,1});
  bool visible=igBeginPopupModal(title,&open,ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);igPopStyleColor(1);igPopStyleVar(2);
  if (!visible) {
    // Closed with Escape or from outside.
    if (!igIsPopupOpen_Str("###clip_player", 0)) clip_player_close();
    return;
  }
  float progress = 0;
  bool busy = save_running(&progress);
  static unsigned audio_seen;bool audio_okay;if(clip_saved_music_result(&audio_seen,&audio_okay)){snprintf(player.notice,sizeof(player.notice),"%s",LocalizeText(audio_okay?"TEXT_PLAYER_MUSIC_EXPORTED":"TEXT_PLAYER_MUSIC_EXPORT_FAILED"));player.notice_error=!audio_okay;player.notice_until=igGetTime()+6;}

  ImVec2 room, pos;
  igGetContentRegionAvail(&room);
  igGetCursorScreenPos(&pos);
  ImVec2 picture_size = {room.x, fmaxf(60, room.y - controls)};
  picture(pos, picture_size, busy);
  ImDrawList* draw = igGetWindowDrawList();
  // Over the picture: how far a save is, or how the last one ended.
  if (busy) {
    ImVec2 a = {pos.x + picture_size.x * .2f, pos.y + picture_size.y * .5f - 12}, b = {pos.x + picture_size.x * .8f, pos.y + picture_size.y * .5f + 12};
    ImDrawList_AddRectFilled(draw, pos, (ImVec2){pos.x + picture_size.x, pos.y + picture_size.y}, 0xa0000000, 0, 0);
    ImDrawList_AddRectFilled(draw, a, b, 0xff303030, 6, 0);
    ImDrawList_AddRectFilled(draw, a, (ImVec2){a.x + (b.x - a.x) * progress, b.y}, 0xffffa040, 6, 0);
    char text[96];
    lock();
    bool converting = saving.converted;
    unlock();
    snprintf(text, sizeof(text), LocalizeText(converting ? "TEXT_PLAYER_CONVERTING" : "TEXT_PLAYER_SAVING"), (int)(progress * 100));
    ImVec2 size;
    igCalcTextSize(&size, text, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){(a.x + b.x - size.x) * .5f, a.y - size.y - 8}, 0xffffffff, text, NULL);
  } else if (igGetTime() < player.notice_until) {
    ImVec2 size;
    igCalcTextSize(&size, player.notice, NULL, false, -1);
    ImVec2 at = {pos.x + (picture_size.x - size.x) * .5f, pos.y + 14};
    ImDrawList_AddRectFilled(draw, (ImVec2){at.x - 10, at.y - 5}, (ImVec2){at.x + size.x + 10, at.y + size.y + 5}, 0xc0000000, 6, 0);
    ImDrawList_AddText_Vec2(draw, at, player.notice_error ? 0xff5a5aff : 0xff80ff90, player.notice, NULL);
  }
  // The controls keep a little away from the window's edges.
  igSetCursorScreenPos((ImVec2){pos.x + margin, pos.y + picture_size.y + style->ItemSpacing.y});
  timeline(room.x - margin * 2);
  igBeginDisabled(busy);
  sound_rows_draw(pos.x + margin, room.x - margin * 2);

  // First row: the time on the left; reverse, play or pause and forward in the middle; the speed on the right.
  ImVec2 row;
  igGetCursorScreenPos(&row);
  float row_left = pos.x + margin, row_right = pos.x + room.x - margin;
  char at[16], total[16], time_text[40];
  clock_text(player.position, at, sizeof(at));
  clock_text(clip_seconds(), total, sizeof(total));
  snprintf(time_text, sizeof(time_text), "%s / %s", at, total);
  ImVec2 time_size;
  igCalcTextSize(&time_size, time_text, NULL, false, -1);
  ImDrawList_AddText_Vec2(draw, (ImVec2){row_left, row.y + (big - time_size.y) * .5f}, igGetColorU32_Col(ImGuiCol_Text, 1), time_text, NULL);
  // The row's three groups, measured first: the sliders narrower when the window is, and the play controls in the
  // middle of the room the two sides leave (never over them).
  const char* speed_label = LocalizeText("TEXT_PLAYER_SPEED");
  ImVec2 speed_size;
  igCalcTextSize(&speed_size, speed_label, NULL, false, -1);
  float transport = small * 2 + big + style->ItemSpacing.x * 2, gap = 16, volume = 90, slider = 130;
  for (int shrink = 0; shrink < 2; shrink++) {
    float left_width = time_size.x + (player.info.audio_rate ? 14 + small + 6 + volume : 0), right_width = speed_size.x + 8 + slider;
    if (left_width + right_width + transport + gap * 2 <= row_right - row_left) break;
    volume = 60; slider = 90;
  }
  float left_end = row_left + time_size.x + (player.info.audio_rate ? 14 + small + 6 + volume : 0), right_start = row_right - slider - 8 - speed_size.x;
  float transport_x = fmaxf(left_end + gap, fminf((row_left + row_right - transport) * .5f, right_start - gap - transport));
  // Beside it, for a clip with sound: the loudspeaker (a click turns the sound off and on) and how loud.
  if (player.info.audio_rate) {
    igSetCursorScreenPos((ImVec2){row_left + time_size.x + 14, row.y + (big - small) * .5f});
    if (icon_button("##mute", small, icon_speaker, .26f, false)) sound_muted = !sound_muted;
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(sound_muted ? "TEXT_PLAYER_UNMUTE" : "TEXT_PLAYER_MUTE"));
    igSameLine(0, 6);
    igSetCursorPosY(igGetCursorPosY() + (small - igGetFrameHeight()) * .5f);
    igSetNextItemWidth(volume);
    int percent = (int)(sound_volume * 100 + .5f);
    if (igSliderInt("##volume", &percent, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
      sound_volume = percent / 100.f;
      sound_muted = false;
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_VOLUME_HINT"));
  }
  igSetCursorScreenPos((ImVec2){transport_x, row.y + (big - small) * .5f});
  if (icon_button("##reverse", small, icon_reverse, .24f, player.playing && player.direction < 0)) play(-1);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_REVERSE"));
  igSameLine(0, -1);
  igSetCursorScreenPos((ImVec2){transport_x + small + style->ItemSpacing.x, row.y});
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, big * .5f);
  if (icon_button("##play_pause", big, player.playing ? icon_pause : icon_play, .22f, false)) toggle();
  igPopStyleVar(1);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(player.playing ? "TEXT_PLAYER_PAUSE" : "TEXT_PLAYER_PLAY"));
  igSetCursorScreenPos((ImVec2){transport_x + small + big + style->ItemSpacing.x * 2, row.y + (big - small) * .5f});
  if (icon_button("##forward", small, icon_forward, .24f, player.playing && player.direction > 0)) play(1);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_FORWARD"));
  ImDrawList_AddText_Vec2(draw, (ImVec2){row_right - slider - 8 - speed_size.x, row.y + (big - speed_size.y) * .5f}, igGetColorU32_Col(ImGuiCol_TextDisabled, 1), speed_label, NULL);
  igSetCursorScreenPos((ImVec2){row_right - slider, row.y + (big - igGetFrameHeight()) * .5f});
  igSetNextItemWidth(slider);
  igSliderFloat("##speed", &player.speed, .25f, 2, "%.2fx", 0);
  if (player.speed < .25f) player.speed = .25f;
  if (player.speed > 2) player.speed = 2;
  // A right click puts it back to normal.
  if (igIsItemClicked(ImGuiMouseButton_Right)) player.speed = 1;
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_SPEED_HINT"));

  // Second row: the moments on the left, the tools in the middle, the way out on the right.
  row.y += big + style->ItemSpacing.y;
  // Measured first too: the moments (only their targets when the row is short of room), the tools in the middle of
  // what is left, the way out on the right.
  const char* save = LocalizeLabel("TEXT_PLAYER_SAVE_EDIT");
  ImVec2 save_size;
  igCalcTextSize(&save_size, save, NULL, true, -1);
  float tools = small * 6 + save_size.x + style->FramePadding.x * 2 + style->ItemSpacing.x * 6;
  const char* close = LocalizeLabel(busy ? "TEXT_CANCEL_19766ED6" : "TEXT_CLOSE_7D9EB7AC");
  ImVec2 close_size;
  igCalcTextSize(&close_size, close, NULL, true, -1);
  float close_width = close_size.x + style->FramePadding.x * 2 + 12, way_out = close_width + style->ItemSpacing.x + small;
  const char* previous_text = LocalizeText("TEXT_PLAYER_PREVIOUS_MOMENT"), *next_text = LocalizeText("TEXT_PLAYER_NEXT_MOMENT");
  bool compact = false;
  float moments = player.info.moment_count ? moment_width(previous_text, false) + 10 + moment_width(next_text, false) : 0;
  if (moments && moments > row_right - row_left) { compact = true; moments = moment_width(previous_text, true) + 10 + moment_width(next_text, true); }
  igSetCursorScreenPos((ImVec2){row_left+fmaxf(0,(row_right-row_left-moments)*.5f), row.y + (small - igGetFrameHeight()) * .5f});
  if (player.info.moment_count) {
    int before = moment_beside(false), after = moment_beside(true);
    if (moment_button("##previous_moment", previous_text, false, before >= 0, compact)&&before>=0) seek(player.info.moments[before].seconds);
    igSameLine(0, 10);
    if (moment_button("##next_moment", next_text, true, after >= 0, compact)&&after>=0) seek(player.info.moments[after].seconds);
  }
  if(player.info.moment_count)row.y+=small+style->ItemSpacing.y;
  moments=0;
  float tools_x = fmaxf(row_left + gap, fminf((row_left + row_right - tools) * .5f, row_right - way_out - gap - tools));
  igSetCursorScreenPos((ImVec2){tools_x, row.y});
  // The tools: rounded, with a faint outline.
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, 7);
  igPushStyleVar_Float(ImGuiStyleVar_FrameBorderSize, 1);
  // Scissors: turns cutting on and off. The cuts themselves are marked on the timeline.
  if (icon_button("##cut", small, icon_scissors, .28f, player.cutting)) {
    player.cutting = !player.cutting;
    player.cut_from = -1;
  }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(player.cutting ? "TEXT_PLAYER_CUT_END" : "TEXT_PLAYER_CUT_START"));
  igSameLine(0, -1);
  if (icon_button("##crop", small, icon_crop, .28f, player.cropping)) {
    player.cropping = !player.cropping;
    player.crop_dragging = false;
    if (player.cropping) player.playing = false;
  }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(player.cropping ? "TEXT_PLAYER_CROP_DONE" : "TEXT_PLAYER_CROP"));
  igSameLine(0, -1);
  igBeginDisabled(!player.edit_count && player.cut_from < 0);
  if (icon_button("##undo", small, icon_undo, .28f, false)) undo();
  igEndDisabled();
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_UNDO"));
  igSameLine(0, -1);
  igBeginDisabled(!player.info.audio_rate||clip_saved_music_busy());
  if(icon_button("##save_music",small,icon_save_music,.28f,false)){
    bool started=clip_saved_music_start(player.path,player.title);snprintf(player.notice,sizeof(player.notice),"%s",LocalizeText(started?"TEXT_PLAYER_MUSIC_EXPORTING":"TEXT_PLAYER_MUSIC_EXPORT_FAILED"));player.notice_error=!started;player.notice_until=igGetTime()+6;
  }
  igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_PLAYER_MUSIC_EXPORT_HINT"));igSameLine(0,-1);
  // Music: a sound file laid over the clip, as a row under the timeline.
  igBeginDisabled(player.track_count >= MAX_TRACKS);
  if (icon_button("##music", small, icon_music, .28f, false)) {
    player.playing = false;
    igOpenPopup_Str("##music_browser", 0);
  }
  igEndDisabled();
  music_browser();
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText(player.track_count >= MAX_TRACKS ? "TEXT_PLAYER_MUSIC_FULL" : "TEXT_PLAYER_MUSIC_ADD"));
  igSameLine(0, -1);
  igBeginDisabled(!edited() || player.cut_from >= 0 || player.crop_dragging);
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0.20f, 0.31f, 0.21f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0.24f, 0.40f, 0.26f, 1});
  if (igButton(save, (ImVec2){0, small})) {
    player.cropping = false;
    save_start(SAVE_CLIP, NULL);
  }
  igPopStyleColor(2);
  igEndDisabled();
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText(account_verified ? "TEXT_PLAYER_SAVE_EDIT_HINT" : "TEXT_PLAYER_SAVE_EDIT_HINT_MARK"));
  // Convert: the clip as it is now, written in another format to a file outside the game.
  // Windows' converters only: a phone has none.
#ifndef __ANDROID__
  igSameLine(0, -1);
  igBeginDisabled(player.cut_from >= 0 || player.crop_dragging);
  if (icon_button("##convert", small, icon_convert, .3f, false)) {
    player.cropping = false;
    player.playing = false;
    convert_start();
  }
  igEndDisabled();
#else
  (void)convert_start;
#endif
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText(account_verified ? "TEXT_PLAYER_CONVERT_HINT" : "TEXT_PLAYER_CONVERT_HINT_MARK"));
  igEndDisabled();

  // On the right: the computer's own player, and Close (or Cancel while a save runs).
  igSetCursorScreenPos((ImVec2){row_right - close_width - style->ItemSpacing.x - small, row.y});
  igBeginDisabled(busy);
  if (icon_button("##outside", small, icon_media_player, .34f, false)) {
    player.playing = false;
#ifdef _WIN32
    char full[MAX_PATH];
    if (GetFullPathNameA(player.path, sizeof(full), full, NULL)) ShellExecuteA(NULL, "open", full, NULL, NULL, SW_SHOWNORMAL);
#endif
  }
  igEndDisabled();
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_PLAYER_OPEN_OUTSIDE_HINT"));
  igSameLine(0, -1);
  if (igButton(close, (ImVec2){close_width, small})) {
    if (busy) {
      lock();
      saving.cancel = true;
      unlock();
    } else open = false;
  }
  igPopStyleVar(2);
  igSetCursorScreenPos((ImVec2){row_left, row.y + small});
  igDummy((ImVec2){0, margin});
  // Space plays and pauses; the arrows step five seconds.
  if (!busy && igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !igIsAnyItemActive()) {
    if (igIsKeyPressed_Bool(ImGuiKey_Space, false)) toggle();
    if (igIsKeyPressed_Bool(ImGuiKey_LeftArrow, true)) seek(player.position - 5);
    if (igIsKeyPressed_Bool(ImGuiKey_RightArrow, true)) seek(player.position + 5);
  }
  if (!open) {
    igCloseCurrentPopup();
    clip_player_close();
  }
  igEndPopup();
}
