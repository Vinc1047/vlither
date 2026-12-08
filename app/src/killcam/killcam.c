/*
 * File:   app/src/killcam/killcam.c
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - kill clips, Save That and Full Recording; FPS cap and Save That reach follow the VIP level (vip_rate_cap, save_that_max)
 *  - My Clips lists only the signed-in account's clips (clip_owners.txt); every new place that saves a clip must call killcam_clip_owner_set
 *  - frames are compressed by encoder threads (encode_step) and taken by the worker in order; queue entries are found by pixels, not index
 */
#include "../game/hotkey_binding.h"
#include "killcam.h"
#include "../windows_cursor.h"

#include "../external/mongoose.h"
#include <math.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <shellapi.h>
#else
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <windows.h>
#endif
#endif

#include "../localization.h"
#include "../user.h"
#include "clip_writer.h"
#include "../network/game_servers.h"
#include "clip_privacy.h"
#include "clip_player.h"
#include "audio_capture.h"
#include "../ui/music_audio.h"
#include "../ui/skin_editor.h"
#include "watermark.h"
#include "../ui/social_ui.h"
#include "../ui/clip_repository.h"
#include "../ui/clip_delete_confirm.h"
#include "clip_upload.h"
#include "../imgui_setup.h"
#include "../ui/settings.h"
#include "../ui/picture_atlas.h"
#include "../ui/popup_utils.h"
#include "../network/server.h"
#include "../../../thermite/src/external/stb/stb_image.h"

#define SESSION_FOLDER CLIP_FOLDER "/session"
#define MAX_CLIPS 64
#define MAX_CLIP_SECONDS 60
#define MOMENT_LOG 256
#define THUMB_W 64
#define THUMB_H 36
#define SAVED_THUMB_W 256
#define SAVED_THUMB_H 144
// Frames waiting to be compressed or being compressed. raw_limit (set at start) is what is used of it.
#define RAW_QUEUE 10
#define RAW_QUEUE_BYTES ((size_t)200 * 1024 * 1024)
#define ENCODERS_MAX 5
// Icon font: a film strip, an open folder.
#define ICON_FILM "\ue913"
#define ICON_FOLDER "\ue930"
#define ICON_COG "\ue994"
#define ICON_INFO "\uea0c"
#define ICON_TRASH "\ue9ac"
#define ICON_UPLOAD "\ue9c3"
#define ICON_CLOUD "\ue9c1"
#define ICON_STAR "\ue9d9"
#define FAVORITES_DAY -1  // open_day of the Favorites folder
#define FAVORITES_FILE "app/res/user/favorite_clips.txt"

// Height in pixels (0: the window's own) and JPEG quality of each quality setting.
static const struct { int height, jpeg; } qualities[KILL_CAM_QUALITIES] = {
    {240, 55}, {360, 62}, {480, 70}, {720, 78}, {0, 85}};

typedef struct kill_clip {
 clip_context context;
  char path[260];
  time_t at;
  int score, kills;
  float seconds;
  bool saved, removed, announced;
  bool has_thumb;
  uint32_t thumb[THUMB_W * THUMB_H];
} kill_clip;

typedef struct raw_frame {
 clip_privacy privacy;
  uint8_t* pixels;
  int width, height;
  double time;
  // Filled by whichever thread compresses it (encode_step); the worker takes the frames in order once done.
  int state;  // RAW_WAITING, RAW_ENCODING, RAW_DONE
  uint8_t* jpeg;
  size_t length;
} raw_frame;
enum { RAW_WAITING, RAW_ENCODING, RAW_DONE };

// ---- threads --------------------------------------------------------------
#ifdef _WIN32
static CRITICAL_SECTION lock_handle;
static HANDLE worker_handle, encoder_handles[ENCODERS_MAX];
static void lock_init(void) { InitializeCriticalSection(&lock_handle); }
static void lock(void) { EnterCriticalSection(&lock_handle); }
static void unlock(void) { LeaveCriticalSection(&lock_handle); }
static void nap(void) { Sleep(4); }
static void make_folder(const char* path) { _mkdir(path); }
#else
static pthread_mutex_t lock_handle = PTHREAD_MUTEX_INITIALIZER;
static pthread_t worker_handle, encoder_handles[ENCODERS_MAX];
static void lock_init(void) {}
static void lock(void) { pthread_mutex_lock(&lock_handle); }
static void unlock(void) { pthread_mutex_unlock(&lock_handle); }
static void nap(void) { usleep(4000); }
static void make_folder(const char* path) { mkdir(path, 0755); }
#endif
// A clock fine enough to pace frames: the usual millisecond tick on Windows
// only moves every 16 ms or so, which capped recording near 20 frames a second.
static double seconds_now(void) {
#ifdef _WIN32
  static LARGE_INTEGER frequency;
  LARGE_INTEGER count;
  if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
  QueryPerformanceCounter(&count);
  return (double)count.QuadPart / (double)frequency.QuadPart;
#else
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec + now.tv_nsec / 1e9;
#endif
}

// ---- shared between the game thread and the worker (under the lock) --------
static struct {
 clip_context context;
  raw_frame raw[RAW_QUEUE];
  int raw_count;
  // The clip being waited for: footage from `from` to `to`.
  struct {
    bool active, has_thumb;
    clip_context context;
    double from, to, kill_time;
    int score, kills;
    time_t at;
    uint32_t thumb[THUMB_W * THUMB_H];
  } pending;
  bool flush;      // the game ended: finish the pending clip now, forget the footage
  bool quit;
  bool writing;    // the worker is writing a clip to disk
  double keep;     // seconds of footage to hold on to
  bool watermark;  // the account is not verified: clips carry the client's name
  int jpeg_quality;
  kill_clip clips[MAX_CLIPS];
  int clip_count;
  unsigned serial; // names the session files
  // A full recording (VIP members): while `on`, every frame also goes straight
  // to a file of its own, whatever its length.
  struct {
    bool on, paused;   // paused: no frames are written (by the player, or between two games)
    double skipped;    // the seconds paused so far, taken off each frame's time
    char base[200];    // the file's path without ".avi"
    bool failed;       // the file could not be written: the recording has stopped
    int parts;         // files finished
  } full;
  // Kills and deaths as they happen, for the player's timeline: the last
  // MOMENT_LOG of them, moment_total counting all there ever were.
  struct { double time; int kind; char name[CLIP_MOMENT_NAME]; } moments[MOMENT_LOG];
  unsigned moment_total;
} shared;
static bool worker_started;

// ---- the worker: compresses frames, holds the recent ones, writes clips ----
static clip_frame* ring;
static size_t ring_count, ring_capacity;
static int ring_width, ring_height;
// What the held footage weighs; the oldest goes when it passes the limit, so a
// long Save That at a high quality cannot eat the computer's memory.
static size_t ring_bytes;
#define RING_LIMIT ((size_t)384 * 1024 * 1024)

static void ring_clear(void) {
  for (size_t i = 0; i < ring_count; i++) free(ring[i].data);
  ring_count = 0;
  ring_bytes = 0;
}
static void ring_drop_before(double time) {
  size_t drop = 0;
  while (drop < ring_count && (ring[drop].time < time || ring_bytes > RING_LIMIT)) {
    ring_bytes -= ring[drop].length;
    free(ring[drop++].data);
  }
  if (drop) {
    memmove(ring, ring + drop, (ring_count - drop) * sizeof(ring[0]));
    ring_count -= drop;
  }
}
static void make_thumb(const raw_frame* frame, uint32_t* thumb) {
  for (int y = 0; y < THUMB_H; y++)
    for (int x = 0; x < THUMB_W; x++) {
      int sx = x * frame->width / THUMB_W, sy = y * frame->height / THUMB_H;
      memcpy(&thumb[y * THUMB_W + x], frame->pixels + ((size_t)sy * frame->width + sx) * 4, 4);
      thumb[y * THUMB_W + x] |= 0xff000000u;
    }
}

static void frame_buffer_return(uint8_t* data, size_t bytes);

// The full recording's file, open while it runs (worker only).
static clip_stream* full_stream;
static char full_name[200],full_path[260];
static clip_context full_context;
static int full_part, full_width, full_height;
static void full_finish(void) {
  bool kept = clip_stream_close(full_stream);
  if(kept)clip_context_write(full_path,&full_context);
  full_stream = NULL;
  lock();
  if (kept) shared.full.parts++;
  unlock();
}
// The full recording's sound: its rate (0: none), and the instant up to which it is written.
static int full_audio_rate;
static double full_audio_until;
static bool full_audio_restart;
// real: the frame's instant on the clock itself, where time has the pauses taken off.
static void full_write(const char* base, const uint8_t* jpeg, size_t length, int width, int height, double time, double real) {
  clip_context context;lock();context=shared.context;unlock();
  if(full_stream&&context.known&&strcmp(context.server,full_context.server))full_finish();
  if(full_stream&&context.battledome)full_context.battledome=true;
  // Another picture size (the window was resized), or the file is as large as
  // one may be: the recording goes on in a next file.
  if (full_stream && (width != full_width || height != full_height || clip_stream_full(full_stream))) full_finish();
  if (!full_stream) {
    if (strcmp(base, full_name)) {
      snprintf(full_name, sizeof(full_name), "%s", base);
      full_part = 0;
    }
    char path[260];
    if (full_part++) snprintf(path, sizeof(path), "%s-part%d.avi", base, full_part);
    else snprintf(path, sizeof(path), "%s.avi", base);
    full_audio_rate = audio_capture_rate();
    full_stream = clip_stream_open(path, width, height, full_audio_rate);
    snprintf(full_path,sizeof(full_path),"%s",path);full_context=context;
    full_width = width;
    full_height = height;
    full_audio_restart = true;
  }
  // The sound since the frame before. After a pause, or when it could not keep up, it starts again at this frame.
  if (full_stream && full_audio_rate) {
    if (full_audio_restart || real - full_audio_until > 2 || real < full_audio_until || audio_capture_rate() != full_audio_rate) {
      full_audio_restart = false;
    } else {
      size_t frames = 0;
      int16_t* sound = audio_capture_read(full_audio_until, real, &frames);
      if (sound) clip_stream_audio(full_stream, sound, frames);
      free(sound);
    }
    full_audio_until = real;
  }
  if (!full_stream || !clip_stream_add(full_stream, jpeg, length, time)) {
    // The folder cannot be written, or the disk is full.
    if (full_stream) full_finish();
    lock();
    shared.full.failed = true;
    shared.full.on = false;
    unlock();
  }
}

// Compresses the oldest frame nobody has taken yet; false when there was none. Run by the encoders and the worker:
// stb needs 60 ms for a 1080p frame and 230 ms at 4K, so Full quality on one thread made clips of 4-17 frames a second.
static bool encode_step(void) {
  lock();
  raw_frame* job = NULL;
  for (int i = 0; i < shared.raw_count && !job; i++)
    if (shared.raw[i].state == RAW_WAITING) job = &shared.raw[i];
  if (!job) { unlock(); return false; }
  job->state = RAW_ENCODING;
  raw_frame frame = *job;
  int quality = shared.jpeg_quality;
  bool watermark = shared.watermark;
  unlock();
  if (watermark) watermark_apply(frame.pixels, frame.width, frame.height);
  size_t length = 0;
  uint8_t* jpeg = clip_encode_jpeg(frame.pixels, frame.width, frame.height, quality, &length);
  jpeg = clip_privacy_jpeg(jpeg, &length, &frame.privacy);
  // The worker moves the queue along meanwhile: found again by its pixels.
  lock();
  for (int i = 0; i < shared.raw_count; i++)
    if (shared.raw[i].pixels == frame.pixels) { shared.raw[i].jpeg = jpeg; shared.raw[i].length = length; shared.raw[i].state = RAW_DONE; jpeg = NULL; break; }
  unlock();
  free(jpeg);
  return true;
}

static void worker_step(void) {
  raw_frame frame = {0};
  double keep;
  lock();
  if (shared.raw_count && shared.raw[0].state == RAW_DONE) {
    frame = shared.raw[0];
    memmove(shared.raw, shared.raw + 1, (--shared.raw_count) * sizeof(shared.raw[0]));
  }
  bool waiting = !frame.pixels && shared.raw_count && shared.raw[0].state != RAW_DONE;
  keep = shared.keep;
  bool full_on = shared.full.on, full_paused = shared.full.paused;
  double full_skipped = shared.full.skipped;
  char full_base[sizeof(shared.full.base)];
  memcpy(full_base, shared.full.base, sizeof(full_base));
  unlock();
  // Moments since the last look go into the full recording, on its own clock.
  static unsigned moments_seen;
  struct { double time; int kind; char name[CLIP_MOMENT_NAME]; } fresh[MOMENT_LOG];
  int fresh_count = 0;
  lock();
  if (shared.moment_total - moments_seen > MOMENT_LOG) moments_seen = shared.moment_total - MOMENT_LOG;
  // A kill's victim is named a moment after it (judged): taken once it is a second old.
  for (double now = seconds_now(); moments_seen != shared.moment_total && now - shared.moments[moments_seen % MOMENT_LOG].time >= 1; moments_seen++) {
    fresh[fresh_count].time = shared.moments[moments_seen % MOMENT_LOG].time;
    memcpy(fresh[fresh_count].name, shared.moments[moments_seen % MOMENT_LOG].name, CLIP_MOMENT_NAME);
    fresh[fresh_count++].kind = shared.moments[moments_seen % MOMENT_LOG].kind;
  }
  unlock();
  for (int i = 0; i < fresh_count; i++)
    if (full_stream && full_on && !full_paused && !strcmp(full_base, full_name)) clip_stream_moment(full_stream, fresh[i].kind, fresh[i].time - full_skipped, fresh[i].name);
  // The full recording was stopped, or another one started: its file is finished.
  if (full_stream && (!full_on || strcmp(full_base, full_name))) full_finish();

  // The next frame is not compressed yet: the worker helps rather than waits.
  if (waiting && encode_step()) return;
  if (frame.pixels) {
    // A resize or a quality change: one clip cannot mix picture sizes.
    if (frame.width != ring_width || frame.height != ring_height) {
      ring_clear();
      ring_width = frame.width;
      ring_height = frame.height;
    }
    size_t length = frame.length;
    uint8_t* jpeg = frame.jpeg;
    if (jpeg) {
      if (full_on && !full_paused) full_write(full_base, jpeg, length, frame.width, frame.height, frame.time - full_skipped, frame.time);
      else full_audio_restart = true;
      if (ring_count == ring_capacity) {
        size_t capacity = ring_capacity ? ring_capacity * 2 : 256;
        clip_frame* grown = realloc(ring, capacity * sizeof(ring[0]));
        if (grown) { ring = grown; ring_capacity = capacity; }
      }
      if (ring_count < ring_capacity) {
        ring[ring_count++] = (clip_frame){frame.time, jpeg, length};
        ring_bytes += length;
      } else free(jpeg);
    }
    lock();
    if (shared.pending.active && !shared.pending.has_thumb && frame.time >= shared.pending.kill_time) {
      make_thumb(&frame, shared.pending.thumb);
      shared.pending.has_thumb = true;
    }
    double oldest_needed = frame.time - keep;
    if (shared.pending.active && shared.pending.from < oldest_needed) oldest_needed = shared.pending.from;
    unlock();
    ring_drop_before(oldest_needed);
    frame_buffer_return(frame.pixels, (size_t)frame.width * frame.height * 4);
  }

  // Is the pending clip complete?
  double newest = ring_count ? ring[ring_count - 1].time : 0;
  bool write = false, flushed = false;
  double from = 0, to = 0;
  kill_clip clip = {0};
  unsigned serial = 0;
  lock();
  bool drained = shared.raw_count == 0;
  if (shared.pending.active && ((ring_count && newest >= shared.pending.to) || (shared.flush && drained))) {
    write = true;
    from = shared.pending.from;
    to = shared.pending.to;
    clip.at = shared.pending.at;
    clip.context=shared.pending.context;if(!strcmp(clip.context.server,shared.context.server))clip.context.battledome|=shared.context.battledome;
    clip.score = shared.pending.score;
    clip.kills = shared.pending.kills;
    clip.has_thumb = shared.pending.has_thumb;
    memcpy(clip.thumb, shared.pending.thumb, sizeof(clip.thumb));
    shared.pending.active = false;
    shared.writing = true;
    serial = ++shared.serial;
  }
  if (shared.flush && drained && !shared.pending.active) {
    shared.flush = false;
    flushed = true;
  }
  unlock();

  if (write) {
    size_t first = 0, last = ring_count;
    while (first < ring_count && ring[first].time < from) first++;
    while (last > first && ring[last - 1].time > to) last--;
    bool written = false;
    if (last - first >= 2) {
      snprintf(clip.path, sizeof(clip.path), SESSION_FOLDER "/clip-%u.avi", serial);
      clip.seconds = (float)(ring[last - 1].time - ring[first].time);
      // The kills and the death inside these frames, from the first of them. A death
      // noted a moment after the last frame still belongs to it.
      clip_moment moments[MOMENT_LOG];
      size_t moment_count = 0;
      lock();
      for (unsigned k = shared.moment_total > MOMENT_LOG ? shared.moment_total - MOMENT_LOG : 0; k != shared.moment_total; k++) {
        double seconds = shared.moments[k % MOMENT_LOG].time - ring[first].time;
        if (seconds < 0 || seconds > clip.seconds + .5) continue;
        moments[moment_count] = (clip_moment){(float)fmin(seconds, clip.seconds), shared.moments[k % MOMENT_LOG].kind};
        memcpy(moments[moment_count++].name, shared.moments[k % MOMENT_LOG].name, CLIP_MOMENT_NAME);
      }
      unlock();
      // The sound of these seconds, when sound is recorded.
      clip_audio audio = {audio_capture_rate(), NULL, 0};
      int16_t* sound = audio.rate ? audio_capture_read(ring[first].time, ring[last - 1].time, &audio.frames) : NULL;
      audio.samples = sound;
      written = clip_write_avi(clip.path, ring + first, last - first, ring_width, ring_height, moments, moment_count, sound ? &audio : NULL);
      if(written)clip_context_write(clip.path,&clip.context);
      free(sound);
    }
    lock();
    if (written) {
      // Full: the oldest clip already dealt with makes room.
      if (shared.clip_count == MAX_CLIPS) {
        memmove(shared.clips, shared.clips + 1, (MAX_CLIPS - 1) * sizeof(shared.clips[0]));
        shared.clip_count--;
      }
      shared.clips[shared.clip_count++] = clip;
    }
    shared.writing = false;
    unlock();
  }
  if (flushed) ring_clear();
  if (!frame.pixels && !write) nap();
}

static bool encoders_quit;
#ifdef _WIN32
static DWORD WINAPI encoder_main(void* unused) {
#else
static void* encoder_main(void* unused) {
#endif
  (void)unused;
  for (;;) {
    lock();
    bool quit = encoders_quit;
    unlock();
    if (quit) break;
    if (!encode_step()) nap();
  }
  return 0;
}
static int encoder_count, raw_limit = 3;
static int processor_count(void) {
#ifdef _WIN32
  SYSTEM_INFO info;
  GetSystemInfo(&info);
  return (int)info.dwNumberOfProcessors;
#else
  long n = sysconf(_SC_NPROCESSORS_ONLN);
  return n > 0 ? (int)n : 1;
#endif
}

#ifdef _WIN32
static DWORD WINAPI worker_main(void* unused) {
#else
static void* worker_main(void* unused) {
#endif
  (void)unused;
  for (;;) {
    lock();
    bool quit = shared.quit;
    unlock();
    if (quit) break;
    worker_step();
  }
  if (full_stream) full_finish();
  ring_clear();
  free(ring);
  ring = NULL;
  ring_capacity = 0;
  return 0;
}

// ---- copying frames off the GPU (game thread) -------------------------------
typedef struct capture_slot {
 clip_privacy privacy;
  VkBuffer buffer;
  VmaAllocation memory;
  void* mapped;
  bool pending;
  double time;
} capture_slot;
static struct {
  bool checked, supported;
  VkFormat format;
  VkFilter filter;
  VkImage image;
  VmaAllocation memory;
  int width, height, slot_count;
  capture_slot* slots;
  double next_capture;  // when the next frame is due
} gpu;
static bool recording;
static int capture_quality, capture_rate = 20;
// Whether the account is a VIP member: more than 60 frames a second and Full
// quality are theirs alone. The last answer holds through a social outage.
static bool vip_member;
// The VIP level (VIP_LEVELS.md): 0 none, 1 VIP ... 7 SVIP 3. It sets the fastest recording and Save That's reach.
static int vip_level;
static const int vip_rate_caps[8] = {60, 60, 120, 240, 240, 0, 0, 0}; // 0: no cap from SVIP 1
static int vip_rate_cap(void) { return vip_rate_caps[vip_level < 0 || vip_level > 7 ? 0 : vip_level]; }
// Save That's reach. Past MAX_CLIP_SECONDS (kill clips) it only holds while the ring fits RING_LIMIT: at a high
// quality and frame rate the oldest seconds of a long one go first.
static const int save_that_reach[8] = {30, 30, 30, 60, 120, 120, 180, 320};
static int save_that_max(void) { return save_that_reach[vip_level < 0 || vip_level > 7 ? 0 : vip_level]; }
// The first level above the own one that raises a limit of these tables (0 in vip_rate_caps: no cap), for the
// diamond on its control and its tooltip. 0 when the own level has the most already.
static int vip_next_level(const int table[8]) {
  int own = vip_level < 0 || vip_level > 7 ? 0 : vip_level, now = table[own];
  if (!now) return 0;
  for (int l = own + 1; l < 8; l++) if (!table[l] || table[l] > now) return l;
  return 0;
}
// The diamond for a tiered perk: the next level's, or the own one's at the top.
static int vip_tier_icon(int next) { return next ? next : vip_level > 0 ? vip_level : 1; }
static int save_that_clip_max(void) { return save_that_max() > MAX_CLIP_SECONDS ? save_that_max() : MAX_CLIP_SECONDS; }
static bool keeps_out_laser, keeps_out_crosshair;
bool killcam_keeps_out_laser(void) { return keeps_out_laser; }
bool killcam_keeps_out_crosshair(void) { return keeps_out_crosshair; }
// Whether the account is verified; clips of unverified accounts are watermarked.
static bool account_verified;
#define FREE_RATE 60
// The screen's refresh rate: recording faster than it shows nothing new.
static int refresh_rate(void) {
  static double checked = -10;
  static int rate = 60;
  if (glfwGetTime() >= checked && glfwGetTime() - checked < 5) return rate;
  checked = glfwGetTime();
  GLFWmonitor* monitor = glfwGetPrimaryMonitor();
  const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : NULL;
  rate = mode && mode->refreshRate >= 10 ? mode->refreshRate : 60;
  return rate;
}

static void gpu_release(tcontext* ctx) {
  if (!gpu.image && !gpu.slots) return;
  vkDeviceWaitIdle(ctx->device);
  for (int i = 0; i < gpu.slot_count; i++)
    if (gpu.slots[i].buffer) vmaDestroyBuffer(ctx->allocator, gpu.slots[i].buffer, gpu.slots[i].memory);
  free(gpu.slots);
  gpu.slots = NULL;
  gpu.slot_count = 0;
  if (gpu.image) vmaDestroyImage(ctx->allocator, gpu.image, gpu.memory);
  gpu.image = VK_NULL_HANDLE;
  gpu.width = gpu.height = 0;
}

// Whether this driver can shrink the window's picture into ours.
static bool gpu_supported(tcontext* ctx) {
  if (gpu.checked) return gpu.supported && ctx->swapchain_readable;
  gpu.checked = true;
  VkFormat source = ctx->surface_format.format;
  bool srgb = source == VK_FORMAT_B8G8R8A8_SRGB || source == VK_FORMAT_R8G8B8A8_SRGB || source == VK_FORMAT_A8B8G8R8_SRGB_PACK32;
  // The same encoding as the window, so the copy does not darken or brighten.
  gpu.format = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
  VkFormatProperties from, to;
  vkGetPhysicalDeviceFormatProperties(ctx->ph_device, source, &from);
  vkGetPhysicalDeviceFormatProperties(ctx->ph_device, gpu.format, &to);
  gpu.filter = (from.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
  gpu.supported = (from.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) && (to.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT);
  return gpu.supported && ctx->swapchain_readable;
}

static bool gpu_prepare(tcontext* ctx, int width, int height) {
  if (gpu.image && gpu.width == width && gpu.height == height && gpu.slot_count == ctx->fif) return true;
  gpu_release(ctx);
  if (vmaCreateImage(
          ctx->allocator,
          &(VkImageCreateInfo){.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                               .imageType = VK_IMAGE_TYPE_2D,
                               .format = gpu.format,
                               .extent = {.width = (uint32_t)width, .height = (uint32_t)height, .depth = 1},
                               .mipLevels = 1,
                               .arrayLayers = 1,
                               .samples = VK_SAMPLE_COUNT_1_BIT,
                               .tiling = VK_IMAGE_TILING_OPTIMAL,
                               .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                               .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
                               .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED},
          &(VmaAllocationCreateInfo){.usage = VMA_MEMORY_USAGE_AUTO},
          &gpu.image, &gpu.memory, NULL) != VK_SUCCESS) {
    gpu.image = VK_NULL_HANDLE;
    return false;
  }
  gpu.slots = calloc((size_t)ctx->fif, sizeof(gpu.slots[0]));
  if (!gpu.slots) { gpu_release(ctx); return false; }
  gpu.slot_count = ctx->fif;
  for (int i = 0; i < gpu.slot_count; i++) {
    VmaAllocationInfo info;
    // Read back by the CPU: cached memory, kept mapped.
    if (vmaCreateBuffer(
            ctx->allocator,
            &(VkBufferCreateInfo){.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                                  .size = (VkDeviceSize)width * height * 4,
                                  .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                  .sharingMode = VK_SHARING_MODE_EXCLUSIVE},
            &(VmaAllocationCreateInfo){.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
                                       .usage = VMA_MEMORY_USAGE_AUTO},
            &gpu.slots[i].buffer, &gpu.slots[i].memory, &info) != VK_SUCCESS) {
      gpu.slots[i].buffer = VK_NULL_HANDLE;
      gpu_release(ctx);
      return false;
    }
    gpu.slots[i].mapped = info.pMappedData;
  }
  gpu.width = width;
  gpu.height = height;
  return true;
}

static void barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags from_access,
                    VkAccessFlags to_access, VkPipelineStageFlags from_stage, VkPipelineStageFlags to_stage) {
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

// Frame-sized buffers go round between the game thread and the worker instead
// of being allocated and freed for every frame (8 MB each at 1080p).
#define SPARE_BUFFERS 8
static struct { uint8_t* data; size_t bytes; } spare[SPARE_BUFFERS];
static uint8_t* frame_buffer(size_t bytes) {
  uint8_t* found = NULL;
  lock();
  for (int i = 0; i < SPARE_BUFFERS && !found; i++)
    if (spare[i].data && spare[i].bytes == bytes) { found = spare[i].data; spare[i].data = NULL; }
  unlock();
  return found ? found : malloc(bytes);
}
static void frame_buffer_return(uint8_t* data, size_t bytes) {
  lock();
  for (int i = 0; i < SPARE_BUFFERS; i++) {
    // A free place, or one holding a buffer of another (older) frame size.
    if (spare[i].data && spare[i].bytes == bytes) continue;
    uint8_t* stale = spare[i].data;
    spare[i].data = data;
    spare[i].bytes = bytes;
    data = stale;
    break;
  }
  unlock();
  free(data);
}

// Hands a finished copy to the worker; dropped when it is still busy with the last ones.
static GLFWwindow* recording_window;
static bool capture_os_cursor;
static void queue_frame(const void* pixels, int width, int height, double time,const clip_privacy* privacy) {
  size_t bytes = (size_t)width * height * 4;
  lock();
  // At 4K a frame is 33 MB: fewer of them wait at once.
  bool room = shared.raw_count < raw_limit && (!shared.raw_count || (shared.raw_count + 1) * bytes <= RAW_QUEUE_BYTES);
  unlock();
  if (!room) return;
  uint8_t* copy = frame_buffer(bytes);
  if (!copy) return;
  memcpy(copy, pixels, bytes);
#ifdef _WIN32
  if(capture_os_cursor)windows_cursor_stamp(copy,width,height,recording_window,keeps_out_crosshair&&igGetMouseCursor()!=ImGuiMouseCursor_NotAllowed);
#endif
  lock();
  if (shared.raw_count < raw_limit) {
    shared.raw[shared.raw_count++] = (raw_frame){.privacy=*privacy,.pixels=copy,.width=width,.height=height,.time=time,.state=RAW_WAITING};
    copy = NULL;
  }
  unlock();
  if (copy) frame_buffer_return(copy, bytes);
}

// Runs at the end of every frame, after the window's render pass.
static void capture_frame(tcontext* ctx, VkCommandBuffer cmd, VkImage window_image, void* user) {
  (void)user;
  int index = ctx->current_frame;
  // This frame slot's fence was waited for when the frame began, so the copy
  // it made the last time round has landed.
  if (gpu.slots && index < gpu.slot_count && gpu.slots[index].pending) {
    capture_slot* done = &gpu.slots[index];
    done->pending = false;
    vmaInvalidateAllocation(ctx->allocator, done->memory, 0, VK_WHOLE_SIZE);
    if (recording) queue_frame(done->mapped, gpu.width, gpu.height, done->time,&done->privacy);
  }
  if (!recording || !gpu_supported(ctx) || ctx->size[0] < 16 || ctx->size[1] < 16) return;
  double now = seconds_now();
  if (now < gpu.next_capture - .001) return;
  // The compressor is behind: a frame copied now would only be thrown away
  // when it comes back, so the copy is not made at all.
  lock();
  bool backlog = shared.raw_count >= raw_limit;
  unlock();
  if (backlog) return;

  int height = qualities[capture_quality].height;
  if (!height || height > ctx->size[1]) height = ctx->size[1];
  int width = (int)((double)ctx->size[0] * height / ctx->size[1] + .5);
  width &= ~1;
  height &= ~1;
  if (width < 16 || height < 16 || !gpu_prepare(ctx, width, height) || index >= gpu.slot_count) return;
  // Due times follow a steady beat, so the average matches the chosen rate
  // even when it does not divide the screen's; a long gap starts the beat over.
  double interval = 1.0 / capture_rate;
  gpu.next_capture = now - gpu.next_capture > interval ? now + interval : gpu.next_capture + interval;
  capture_slot* slot = &gpu.slots[index];
 slot->privacy.count=imgui_recording_private_regions(&slot->privacy.rects[0][0],CLIP_PRIVACY_RECTS);

  barrier(cmd, window_image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
          VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  barrier(cmd, gpu.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT,
          VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  vkCmdBlitImage(cmd, window_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, gpu.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                 &(VkImageBlit){.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                .srcOffsets = {{0, 0, 0}, {ctx->size[0], ctx->size[1], 1}},
                                .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                .dstOffsets = {{0, 0, 0}, {width, height, 1}}},
                 gpu.filter);
  barrier(cmd, gpu.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  vkCmdCopyImageToBuffer(cmd, gpu.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, slot->buffer, 1,
                         &(VkBufferImageCopy){.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                              .imageExtent = {(uint32_t)width, (uint32_t)height, 1}});
  barrier(cmd, window_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_READ_BIT, 0,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
  slot->pending = true;
  slot->time = now;
}

// ---- clips on disk (game thread) ---------------------------------------------
static void remove_session_leftovers(void) {
#if defined(_WIN32) || defined(__ANDROID__)
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA(SESSION_FOLDER "\\*.avi", &found);
  if (search == INVALID_HANDLE_VALUE) return;
  do {
    char path[300];
    snprintf(path, sizeof(path), SESSION_FOLDER "/%s", found.cFileName);
    remove(path);
  } while (FindNextFileA(search, &found));
  FindClose(search);
#endif
}
// Plays a clip in the game's own player. The window that asked draws it (see clip_player_window).
// The clip of My Clips played last ("Just Watched"), by file name; kept across runs.
#define JUST_WATCHED_FILE "app/res/user/just_watched_clip.txt"
static char just_watched[96], session_just_watched[260];
static bool just_watched_read;
static const char* last_watched(void) {
  if (!just_watched_read) {
    just_watched_read = true;
    FILE* f = fopen(JUST_WATCHED_FILE, "r");
    if (f) { if (fgets(just_watched, sizeof(just_watched), f)) just_watched[strcspn(just_watched, "\r\n")] = 0; fclose(f); }
  }
  return just_watched;
}
static void remember_watched(const char* path) {
  const char* name = strrchr(path, '/');
  name = name ? name + 1 : path;
  snprintf(just_watched, sizeof(just_watched), "%s", name);
  just_watched_read = true;
  FILE* f = fopen(JUST_WATCHED_FILE, "w");
  if (f) { fprintf(f, "%s\n", just_watched); fclose(f); }
}
enum { PLAYER_OF_SESSION = 1, PLAYER_OF_SAVED };
static void play_clip(const char* path, const char* title, int owner) {
  clip_player_open(path, title, owner);
  snprintf(session_just_watched,sizeof(session_just_watched),"%s",owner==PLAYER_OF_SESSION?path:"");
  remember_watched(path);
}
static void just_watched_badge(void) {
  igSameLine(0,10);ImVec2 at,ts;const char* label=LocalizeText("TEXT_CLIP_JUST_WATCHED");
  igGetCursorScreenPos(&at);igCalcTextSize(&ts,label,NULL,false,-1);
  ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){at.x,at.y-1},(ImVec2){at.x+ts.x+12,at.y+ts.y+1},0xffd08a3a,6,0);
  ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+6,at.y},0xffffffff,label,NULL);igDummy((ImVec2){ts.x+12,ts.y});
}

// Moves a session clip into the clips folder under a name of its own.
static bool save_clip(kill_clip* clip) {
  if (clip->saved || clip->removed) return clip->saved;
  char stamp[32], target[260];
  struct tm* local = localtime(&clip->at);
  if (local) strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local);
  else snprintf(stamp, sizeof(stamp), "%lld", (long long)clip->at);
  for (int attempt = 0; attempt < 100; attempt++) {
    // kill-<time>-score<victim's score> for a kill, clip-<time> for a Save That.
    char name[96];
    if (clip->kills) snprintf(name, sizeof(name), "kill-%s-score%d", stamp, clip->score);
    else snprintf(name, sizeof(name), "clip-%s", stamp);
    if (attempt) snprintf(target, sizeof(target), CLIP_FOLDER "/%s-%d.avi", name, attempt + 1);
    else snprintf(target, sizeof(target), CLIP_FOLDER "/%s.avi", name);
    FILE* taken = fopen(target, "rb");
    if (taken) { fclose(taken); continue; }
    if (rename(clip->path, target) != 0) return false;
    clip_player_moved(clip->path, target);
    if(!strcmp(session_just_watched,clip->path)){snprintf(session_just_watched,sizeof(session_just_watched),"%s",target);remember_watched(target);}
    snprintf(clip->path, sizeof(clip->path), "%s", target);
    killcam_clip_owner_set(target);
    clip->saved = true;
    return true;
  }
  return false;
}
static void delete_clip(kill_clip* clip) {
  if (clip->removed) return;
  clip_player_moved(clip->path, NULL);
  if(!strcmp(session_just_watched,clip->path))session_just_watched[0]=0;
  remove(clip->path);
  clip->removed = true;
  clip->saved = false;
}
static void open_clip_folder(void) {
#ifdef _WIN32
  char folder[MAX_PATH];
  if (GetFullPathNameA(CLIP_FOLDER, sizeof(folder), folder, NULL)) ShellExecuteA(NULL, "open", folder, NULL, NULL, SW_SHOWNORMAL);
#endif
}
// The clips kept in the clips folder, newest first. My Clips shows them as one
// folder per day; the files themselves all lie in the one clips folder.
typedef struct saved_clip {
 char server[64];
 uint64_t bytes,modified;bool selected,drag_selected,battledome,new_known,is_new,library_visible;
 bool context_read; // its server/BattleDome context, read a few clips a frame while My Clips is open
  char name[96];
  int day;          // year * 10000 + month * 100 + day
  long long stamp;  // the day followed by hour, minute and second
  bool thumb_tried;
  float seconds,fps;
  uint64_t thumb_hash;
  uint32_t* thumb;  // THUMB_W x THUMB_H once read from the file
} saved_clip;
typedef struct clip_day {
  int day, first, count;  // its clips are saved[first .. first + count)
  bool selected;
} clip_day;
static saved_clip* saved;
static clip_day* days;
static int saved_count, saved_room, day_count;
// The folders' size in My Clips, in quarter steps around the normal one.
#define FOLDER_ZOOM_MIN -2
#define FOLDER_ZOOM_MAX 6
// The folder that is open (0: the folders themselves are shown).
static int open_day;
static int newest_first(const void* a, const void* b) {
  const saved_clip *x = a, *y = b;
  if (x->stamp != y->stamp) return x->stamp < y->stamp ? 1 : -1;
  if(x->modified!=y->modified)return x->modified<y->modified?1:-1;
  return strcmp(y->name, x->name);
}
// Groups the sorted clips into their days. A day that was selected stays so.
static void build_days(void) {
  clip_day* built = saved_count ? calloc((size_t)saved_count, sizeof(*built)) : NULL;
  int count = 0;
  for (int i = 0; built && i < saved_count; i++) {
    if (count && built[count - 1].day == saved[i].day) { built[count - 1].count++; continue; }
    built[count].day = saved[i].day;
    built[count].first = i;
    built[count].count = 1;
    for (int j = 0; j < day_count; j++)
      if (days[j].day == saved[i].day) built[count].selected = days[j].selected;
    count++;
  }
  free(days);
  days = built;
  day_count = count;
}
// My Clips per account (2026-12-06): clip_owners.txt keeps "<account id> <file name>" a line; a name ending in '*'
// covers every file starting with it (a full recording's parts). Clips without a line (older ones, or saved while
// signed out) go to the first signed-in account that opens My Clips; signed out, only those are shown.
#define CLIP_OWNERS_FILE "app/res/user/clip_owners.txt"
typedef struct clip_owner { unsigned id; char name[96]; } clip_owner;
static clip_owner* owners;
static int owner_count, owner_room;
static bool owners_read;
// The account My Clips was last listed for (-1 never), to list again after a switch.
static long long listed_owner = -1;
static void owners_load(void) {
  if (owners_read) return;
  owners_read = true;
  FILE* f = fopen(CLIP_OWNERS_FILE, "r");
  if (!f) return;
  char line[160];
  while (fgets(line, sizeof(line), f)) {
    unsigned id = 0;
    char name[96] = {0};
    if (sscanf(line, "%u %95[^\r\n]", &id, name) != 2 || !id) continue;
    if (owner_count == owner_room) {
      int room = owner_room ? owner_room * 2 : 64;
      clip_owner* grown = realloc(owners, (size_t)room * sizeof(*owners));
      if (!grown) break;
      owners = grown;
      owner_room = room;
    }
    owners[owner_count].id = id;
    snprintf(owners[owner_count].name, sizeof(owners[0].name), "%s", name);
    owner_count++;
  }
  fclose(f);
}
static void owners_store(void) {
  FILE* f = fopen(CLIP_OWNERS_FILE, "w");
  if (!f) return;
  for (int i = 0; i < owner_count; i++) fprintf(f, "%u %s\n", owners[i].id, owners[i].name);
  fclose(f);
}
static const char* clip_file_name(const char* path) {
  const char* slash = strrchr(path, '/');
  const char* back = strrchr(path, '\\');
  if (back && (!slash || back > slash)) slash = back;
  return slash ? slash + 1 : path;
}
// 0: nobody's yet. An exact line wins over a '*' one.
static unsigned owner_of(const char* name) {
  owners_load();
  unsigned prefix = 0;
  for (int i = 0; i < owner_count; i++) {
    size_t n = strlen(owners[i].name);
    if (n && owners[i].name[n - 1] == '*') { if (!prefix && !strncmp(name, owners[i].name, n - 1)) prefix = owners[i].id; }
    else if (!strcmp(name, owners[i].name)) return owners[i].id;
  }
  return prefix;
}
// id 0 drops the line. Not stored here: the caller stores once it is done.
static void owner_put(const char* name, unsigned id) {
  owners_load();
  for (int i = 0; i < owner_count; i++)
    if (!strcmp(owners[i].name, name)) {
      if (id) owners[i].id = id;
      else owners[i] = owners[--owner_count];
      return;
    }
  if (!id || strlen(name) >= sizeof(owners[0].name)) return;
  if (owner_count == owner_room) {
    int room = owner_room ? owner_room * 2 : 64;
    clip_owner* grown = realloc(owners, (size_t)room * sizeof(*owners));
    if (!grown) return;
    owners = grown;
    owner_room = room;
  }
  owners[owner_count].id = id;
  snprintf(owners[owner_count].name, sizeof(owners[0].name), "%s", name);
  owner_count++;
}
void killcam_clip_owner_set(const char* path) {
  unsigned id = ui_social_session_id();
  if (!id) return;
  owner_put(clip_file_name(path), id);
  owners_store();
}
static void scan_saved(void) {
  for (int i = 0; i < saved_count; i++) free(saved[i].thumb);
  saved_count = 0;
#if defined(_WIN32) || defined(__ANDROID__)
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA(CLIP_FOLDER "\\*.avi", &found);
  if (search != INVALID_HANDLE_VALUE) {
    do {
      if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || strlen(found.cFileName) >= sizeof(saved[0].name)) continue;
      if (saved_count == saved_room) {
        int room = saved_room ? saved_room * 2 : 128;
        saved_clip* grown = realloc(saved, (size_t)room * sizeof(*saved));
        if (!grown) break;
        saved = grown;
        saved_room = room;
      }
      saved_clip* clip = &saved[saved_count++];
      memset(clip, 0, sizeof(*clip));
      snprintf(clip->name, sizeof(clip->name), "%s", found.cFileName);
 clip->bytes=((uint64_t)found.nFileSizeHigh<<32)|found.nFileSizeLow;
 clip->modified=((uint64_t)found.ftLastWriteTime.dwHighDateTime<<32)|found.ftLastWriteTime.dwLowDateTime;
      // Opening each file here froze My Clips with a big folder (user, 2026-11-14): the context is
      // now read progressively by library_read_contexts() while the page stays open.

      // Edited clips sort by completion time, including long saves that finish
      // after other clips. Other dated clips retain their original capture date.
      int year, month, day, hour, minute, second;
      const char* dash = strchr(clip->name, '-');
      if (strstr(clip->name,"-edit") || !dash || sscanf(dash, "-%4d%2d%2d-%2d%2d%2d", &year, &month, &day, &hour, &minute, &second) != 6 ||
          month < 1 || month > 12 || day < 1 || day > 31) {
        year = 1970, month = 1, day = 1, hour = minute = second = 0;
#ifdef __ANDROID__
        time_t seconds = (time_t)((int64_t)(clip->modified / 10000000ull) - 11644473600ll);
        struct tm written;
        if (clip->modified && localtime_r(&seconds, &written)) {
          year = written.tm_year + 1900; month = written.tm_mon + 1; day = written.tm_mday;
          hour = written.tm_hour; minute = written.tm_min; second = written.tm_sec;
        }
#else
        FILETIME local;
        SYSTEMTIME written;
        if (FileTimeToLocalFileTime(&found.ftLastWriteTime, &local) && FileTimeToSystemTime(&local, &written))
          year = written.wYear, month = written.wMonth, day = written.wDay, hour = written.wHour, minute = written.wMinute, second = written.wSecond;
#endif
      }
      clip->day = year * 10000 + month * 100 + day;
      clip->stamp = (long long)clip->day * 1000000 + hour * 10000 + minute * 100 + second;
    } while (FindNextFileA(search, &found));
    FindClose(search);
  }
#endif
  // Only the signed-in account's clips; ones of nobody's become its own here.
  unsigned account = ui_social_session_id();
  bool claimed = false;
  int kept = 0;
  for (int i = 0; i < saved_count; i++) {
    unsigned owner = owner_of(saved[i].name);
    if (!owner && account) { owner_put(saved[i].name, account); owner = account; claimed = true; }
    if (owner == account) saved[kept++] = saved[i];
  }
  saved_count = kept;
  if (claimed) owners_store();
  listed_owner = account;
  if (saved_count) qsort(saved, (size_t)saved_count, sizeof(saved[0]), newest_first);
  build_days();
}
static void set_favorite(const char* name, bool on);
// A few clips' contexts (server, BattleDome) a frame, newest first; only called while My Clips is open.
static void library_read_contexts(int budget){
 for(int i=0;i<saved_count&&budget>0;i++){saved_clip* clip=&saved[i];if(clip->context_read)continue;clip->context_read=true;budget--;
  char context_path[300];snprintf(context_path,sizeof(context_path),CLIP_FOLDER "/%s",clip->name);clip_context context;if(clip_context_read(context_path,&context)){snprintf(clip->server,sizeof(clip->server),"%s",context.server);const game_server_place* place=game_servers_find(context.server);clip->battledome=context.battledome||(place&&place->battledome);}}
}
// Deletes the clips saved[first .. first + count) from the disk and the list.
static void remove_saved(int first,int count){
 for(int i=first+count-1;i>=first;i--){char path[300];snprintf(path,sizeof(path),CLIP_FOLDER "/%s",saved[i].name);clip_player_moved(path,NULL);
 if(remove(path)!=0){ui_social_notify(LocalizeText("TEXT_CLIP_DELETE_FAILED"),true);continue;}
 set_favorite(saved[i].name,false);owner_put(saved[i].name,0);owners_store();free(saved[i].thumb);memmove(&saved[i],&saved[i+1],(size_t)(saved_count-i-1)*sizeof(saved[0]));saved_count--;
 }
}
// Favorites: the clips the player starred, by file name, one a line. They stay in their day's folder too.
static char (*favorites)[96];
static int favorite_count, favorite_room;
static bool favorites_read;
static void read_favorites(void) {
  if (favorites_read) return;
  favorites_read = true;
  FILE* f = fopen(FAVORITES_FILE, "r");
  if (!f) return;
  char line[160];
  while (fgets(line, sizeof(line), f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!line[0] || strlen(line) >= 96) continue;
    if (favorite_count == favorite_room) {
      int room = favorite_room ? favorite_room * 2 : 32;
      void* grown = realloc(favorites, (size_t)room * sizeof(*favorites));
      if (!grown) break;
      favorites = grown, favorite_room = room;
    }
    snprintf(favorites[favorite_count++], 96, "%s", line);
  }
  fclose(f);
}
static void save_favorites(void) {
  FILE* f = fopen(FAVORITES_FILE, "w");
  if (!f) return;
  for (int i = 0; i < favorite_count; i++) fprintf(f, "%s\n", favorites[i]);
  fclose(f);
}
static int favorite_index(const char* name) {
  read_favorites();
  for (int i = 0; i < favorite_count; i++)
    if (!strcmp(favorites[i], name)) return i;
  return -1;
}
static void set_favorite(const char* name, bool on) {
  int at = favorite_index(name);
  if (on && at < 0) {
    if (favorite_count == favorite_room) {
      int room = favorite_room ? favorite_room * 2 : 32;
      void* grown = realloc(favorites, (size_t)room * sizeof(*favorites));
      if (!grown) return;
      favorites = grown, favorite_room = room;
    }
    snprintf(favorites[favorite_count++], 96, "%s", name);
  } else if (!on && at >= 0) {
    memmove(&favorites[at], &favorites[at + 1], (size_t)(favorite_count - at - 1) * sizeof(*favorites));
    favorite_count--;
  } else return;
  save_favorites();
}
// How many of the clips in the folder are favorites.
static int favorites_present(void) {
  int n = 0;
  for (int i = 0; i < saved_count; i++) n += favorite_index(saved[i].name) >= 0;
  return n;
}
// Whether anything is saved; looked up at most every two seconds.
static bool any_saved(void) {
  static double checked = -10;
  static bool any;
  if (igGetTime() - checked < 2) return any;
  checked = igGetTime();
  any = false;
#if defined(_WIN32) || defined(__ANDROID__)
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA(CLIP_FOLDER "\\*.avi", &found);
  if (search != INVALID_HANDLE_VALUE) { any = true; FindClose(search); }
#endif
  return any;
}
// A saved clip's picture: a frame from about where the kill is.
static void load_saved_thumb(saved_clip* clip) {
  clip->thumb_tried = true;
  char path[300];
  snprintf(path, sizeof(path), CLIP_FOLDER "/%s", clip->name);
  clip_info info={0};if(clip_info_read(path,&info)){clip->seconds=info.rate>0?(float)(info.count/info.rate):0;clip->fps=info.rate;clip_info_free(&info);}
  size_t length = 0;
  uint8_t* jpeg = clip_read_frame(path, .66, &length);
  if (!jpeg) return;
  int width = 0, height = 0, channels = 0;
  uint8_t* pixels = length <= 0x7fffffff ? stbi_load_from_memory(jpeg, (int)length, &width, &height, &channels, 4) : NULL;
  free(jpeg);
  if (!pixels) return;
  if (width > 0 && height > 0 && (clip->thumb = malloc(SAVED_THUMB_W * SAVED_THUMB_H * sizeof(uint32_t)))) {
    float scale=fmaxf((float)SAVED_THUMB_W/width,(float)SAVED_THUMB_H/height);
    for(int y=0;y<SAVED_THUMB_H;y++)for(int x=0;x<SAVED_THUMB_W;x++){
      int sx=(int)((x-SAVED_THUMB_W*.5f)/scale+width*.5f),sy=(int)((y-SAVED_THUMB_H*.5f)/scale+height*.5f);
      if(sx<0)sx=0;if(sx>=width)sx=width-1;if(sy<0)sy=0;if(sy>=height)sy=height-1;
      memcpy(&clip->thumb[y*SAVED_THUMB_W+x],pixels+((size_t)sy*width+sx)*4,4);
    }
  }
  stbi_image_free(pixels);
}

// ---- the game side: kills, windows, toast --------------------------------------
static bool settings_open, settings_focus, clips_open, needs_review, saved_open;
static bool was_recording, was_connected;
static int last_kills;
static struct {
  double until;
  bool has_thumb, manual;
  const char* notice;  // a text of its own instead of a clip's line
  uint32_t thumb[THUMB_W * THUMB_H];
} toast;
static void show_notice(const char* text_id) {
  toast.until = igGetTime() + 4;
  toast.has_thumb = false;
  toast.notice = text_id;
}

// A clip's small picture.
static void draw_thumb(ImDrawList* draw, const uint32_t* thumb, ImVec2 pos, float width, float height) {
  // One textured quad from the shared picture texture.
  if (picture_atlas_draw(draw, thumb, THUMB_W, THUMB_H, pos, (ImVec2){pos.x + width, pos.y + height}, 0)) return;
  // old render method: one rectangle per pixel (2304 a thumbnail). Still used
  // for the one frame before a new picture reaches the GPU.
  for (int y = 0; y < THUMB_H; y++)
    for (int x = 0; x < THUMB_W; x++)
      ImDrawList_AddRectFilled(draw, (ImVec2){pos.x + x * width / THUMB_W, pos.y + y * height / THUMB_H},
                               (ImVec2){pos.x + (x + 1) * width / THUMB_W, pos.y + (y + 1) * height / THUMB_H}, thumb[y * THUMB_W + x], 0, 0);
}

// The play mark over a clip's picture while the pointer is on its row.
static void draw_play_mark(ImDrawList* draw, ImVec2 pos, float width, float height) {
  ImVec2 c = {pos.x + width * .5f, pos.y + height * .5f};
  ImDrawList_AddRectFilled(draw, pos, (ImVec2){pos.x + width, pos.y + height}, 0x50000000, 0, 0);
  ImDrawList_AddCircleFilled(draw, c, 17, 0xc0000000, 32);
  ImDrawList_AddCircle(draw, c, 17, 0xffffffff, 32, 1.5f);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x - 5, c.y - 9}, (ImVec2){c.x - 5, c.y + 9}, (ImVec2){c.x + 10, c.y}, 0xffffffff);
}
// A button whose icon keeps a colour of its own, left of the text.
static bool icon_button(const char* id, const char* icon, ImU32 icon_color, const char* text, float width) {
  ImVec2 icon_size, text_size, min, max;
  float frame_height=igGetFrameHeight();bool scaled=false;
  igCalcTextSize(&icon_size, icon, NULL, false, -1);
  igCalcTextSize(&text_size, text, NULL, false, -1);
  unsigned code=0;igImTextCharFromUtf8(&code,icon,NULL);
  const ImFontGlyph* glyph=ImFontBaked_FindGlyph(igGetFontBaked(),code);
  if(glyph)icon_size.x=glyph->X1-glyph->X0;
  float content = icon_size.x + 7 + text_size.x;
  if (width <= 0) width = content + igGetStyle()->FramePadding.x * 2 + 4;
  if(content>width-igGetStyle()->FramePadding.x*2){
    float scale=fmaxf(.55f,(width-igGetStyle()->FramePadding.x*2)/content);igPushFont(igGetFont(),igGetFontSize()*scale);scaled=true;
    igCalcTextSize(&text_size,text,NULL,false,-1);glyph=ImFontBaked_FindGlyph(igGetFontBaked(),code);if(glyph)icon_size.x=glyph->X1-glyph->X0;content=icon_size.x+7+text_size.x;
  }
  bool pressed = igButton(id, (ImVec2){width, frame_height});
  igGetItemRectMin(&min);
  igGetItemRectMax(&max);
  float x = min.x + (max.x - min.x - content) * .5f, y = min.y + (max.y - min.y - text_size.y) * .5f;
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddText_Vec2(draw, (ImVec2){glyph?roundf(x-glyph->X0):x,glyph?roundf(min.y+(max.y-min.y-glyph->Y0-glyph->Y1)*.5f):y}, icon_color, icon, NULL);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x + icon_size.x + 7, y}, igGetColorU32_Col(ImGuiCol_Text, 1), text, NULL);
  if(scaled)igPopFont();
  return pressed;
}
static bool folder_button(void) {
  bool pressed = icon_button("##open_clip_folder", ICON_FOLDER, 0xff4cc8ff, LocalizeText("TEXT_KILLCAM_OPEN_FOLDER"), 0);
  if (pressed) open_clip_folder();
  return pressed;
}
// An icon button the frame's height (an icon font glyph), with its tooltip.
static bool icon_action(const char* glyph_id, const char* tooltip) {
  float side = igGetFrameHeight();
  unsigned glyph=0;igImTextCharFromUtf8(&glyph,glyph_id,NULL);
  const char* id=strstr(glyph_id,"##");
  bool pressed = ui_social_icon_button(id?id:"##clip_action",glyph,(ImVec2){side+6,side});
  if (igIsItemHovered(0)) igSetTooltip("%s", tooltip);
  return pressed;
}
static void push_green(void) {
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0.20f, 0.31f, 0.21f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0.24f, 0.40f, 0.26f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){0.17f, 0.26f, 0.18f, 1});
}
static void push_red(void) {
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.55f, .16f, .16f, .55f});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.80f, .20f, .20f, .90f});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.95f, .25f, .25f, 1});
}

// Tints a slider or dropdown by how heavy its value is on the computer:
// 0 green, 1 orange, 2 red. Seven colours to pop.
static void push_cost(int level) {
  static const float tints[3][3] = {{.20f, .62f, .30f}, {.85f, .55f, .15f}, {.85f, .22f, .22f}};
  const float* c = tints[level < 0 ? 0 : level > 2 ? 2 : level];
  igPushStyleColor_Vec4(ImGuiCol_FrameBg, (ImVec4){c[0], c[1], c[2], .30f});
  igPushStyleColor_Vec4(ImGuiCol_FrameBgHovered, (ImVec4){c[0], c[1], c[2], .42f});
  igPushStyleColor_Vec4(ImGuiCol_FrameBgActive, (ImVec4){c[0], c[1], c[2], .55f});
  igPushStyleColor_Vec4(ImGuiCol_SliderGrab, (ImVec4){c[0], c[1], c[2], 1});
  igPushStyleColor_Vec4(ImGuiCol_SliderGrabActive, (ImVec4){fminf(1, c[0] + .15f), fminf(1, c[1] + .15f), fminf(1, c[2] + .15f), 1});
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){c[0], c[1], c[2], .55f});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){c[0], c[1], c[2], .75f});
}
// Up to Medium green, High orange, Full red.
static int quality_cost(int quality) { return quality >= KILL_CAM_FULL ? 2 : quality > KILL_CAM_MEDIUM ? 1 : 0; }
// Up to 60 green, up to 120 orange, beyond that red.
static int rate_cost(int rate) { return rate > 120 ? 2 : rate > 60 ? 1 : 0; }

// A kill or the death, for the timeline of whatever clip holds this instant.
static void note_moment(int kind) {
  lock();
  shared.moments[shared.moment_total % MOMENT_LOG].time = seconds_now();
  shared.moments[shared.moment_total % MOMENT_LOG].kind = kind;
  shared.moments[shared.moment_total % MOMENT_LOG].name[0] = 0;
  shared.moment_total++;
  unlock();
}
void killcam_note_death(void) {
  if (worker_started) note_moment(CLIP_MOMENT_DEATH);
}
static void note_kill(const user_settings* usrs, int score, int kills, double when) {
  lock();
  if (shared.pending.active) {
    // Another kill before the clip closed: one longer clip holding both.
    double to = when + usrs->kill_cam_after;
    if (to - shared.pending.from > MAX_CLIP_SECONDS) to = shared.pending.from + MAX_CLIP_SECONDS;
    if (to > shared.pending.to) shared.pending.to = to;
    shared.pending.kills += kills;
    if (score > shared.pending.score) shared.pending.score = score;
  } else {
    shared.pending.active = true;
    shared.pending.context=shared.context;
    shared.pending.has_thumb = false;
    shared.pending.kill_time = when;
    shared.pending.from = when - usrs->kill_cam_before;
    shared.pending.to = when + usrs->kill_cam_after;
    shared.pending.score = score;
    shared.pending.kills = kills;
    shared.pending.at = time(NULL);
  }
  unlock();
}

// How long Save That reaches back: the setting, up to the VIP level's reach (save_that_max).
static int save_that_length(const user_settings* usrs) {
  int limit = save_that_max(), seconds = usrs->save_that_seconds;
  return seconds < 5 ? 5 : seconds > limit ? limit : seconds;
}
// Save That: the last seconds of gameplay become a clip now (kills: 0 marks it as one).
static void save_that(const user_settings* usrs) {
  double now = seconds_now();
  lock();
  if (shared.pending.active) {
    // A kill clip is still open: it grows to hold this stretch as well.
    if (now - save_that_length(usrs) < shared.pending.from) shared.pending.from = now - save_that_length(usrs);
    if (now > shared.pending.to) shared.pending.to = now;
    if (shared.pending.to - shared.pending.from > save_that_clip_max()) shared.pending.from = shared.pending.to - save_that_clip_max();
  } else {
    shared.pending.active = true;
    shared.pending.context=shared.context;
    shared.pending.has_thumb = false;
    shared.pending.kill_time = now;
    shared.pending.from = now - save_that_length(usrs);
    shared.pending.to = now;
    shared.pending.score = 0;
    shared.pending.kills = 0;
    shared.pending.at = time(NULL);
  }
  unlock();
}

// The score of the snake a kill was. The game only says "you killed
// something"; the victim is the snake seen dying around that moment whose
// head was nearest the player's body. -1 when none fits (it died out of view).
// on_screen: whether that snake's head was within the screen when it died; name: its snake name ("" for none).
static int victim_score(tenv* env, double kill_clock, bool* on_screen, char* name, size_t name_size) {
  game_data* game = &env->usr->gdata;
  server_death deaths[32];
  int count = server_recent_deaths(kill_clock - 1.0, deaths, 32), best = -1;
  float best_distance = 400.f * 400.f;
  ImGuiViewport* viewport = igGetMainViewport();
  *on_screen = false;
  if (name_size) name[0] = 0;
  const snake* me = NULL;
  for (int i = 0; i < tdarray_length(game->data.snakes); i++)
    if (game->data.snakes[i].id == game->data.snake_id && game->data.snake_id >= 0) me = &game->data.snakes[i];
  if (!me) return -1;
  for (int d = 0; d < count; d++) {
    float dx = deaths[d].x - (me->xx + me->fx), dy = deaths[d].y - (me->yy + me->fy), nearest = dx * dx + dy * dy;
    for (int k = 0; me->pts && k < tdarray_length(me->pts); k++) {
      dx = deaths[d].x - (me->pts[k].xx + me->pts[k].fx);
      dy = deaths[d].y - (me->pts[k].yy + me->pts[k].fy);
      if (dx * dx + dy * dy < nearest) nearest = dx * dx + dy * dy;
    }
    if (nearest < best_distance) {
      best_distance = nearest;
      best = deaths[d].score;
      snprintf(name, name_size, "%s", deaths[d].nick);
      *on_screen = fabsf(deaths[d].x - game->data.view_xx) * game->data.gsc <= viewport->Size.x * .5f &&
                   fabsf(deaths[d].y - game->data.view_yy) * game->data.gsc <= viewport->Size.y * .5f;
    }
  }
  return best < 0 && count == 0 ? -1 : best;
}

static void draw_toast(bool hidden) {
  if (hidden || igGetTime() >= toast.until) return;
  ImGuiViewport* viewport = igGetMainViewport();
  ImDrawList* draw = igGetForegroundDrawList_ViewportPtr(viewport);
  const char* text = LocalizeText(toast.notice ? toast.notice : toast.manual ? "TEXT_KILLCAM_SAVED_THAT" : "TEXT_KILLCAM_RECORDED");
  ImVec2 size;
  igCalcTextSize(&size, text, NULL, false, -1);
  float thumb_width = toast.has_thumb ? 64 : 0, height = 36 + 16, width = 12 + thumb_width + (toast.has_thumb ? 10 : 0) + size.x + 14;
  ImVec2 min = {viewport->Pos.x + (viewport->Size.x - width) * .5f, viewport->Pos.y + 56}, max = {min.x + width, min.y + height};
  ImDrawList_AddRectFilled(draw, min, max, 0xf01c1611, 6, 0);
  ImDrawList_AddRect(draw, min, max, 0xff3c3cdc, 6, 0, 1.5f);
  if (toast.has_thumb) {
    draw_thumb(draw, toast.thumb, (ImVec2){min.x + 12, min.y + 8}, 64, 36);
    ImDrawList_AddRect(draw, (ImVec2){min.x + 12, min.y + 8}, (ImVec2){min.x + 76, min.y + 44}, 0xff000000, 0, 0, 1);
  }
  ImDrawList_AddText_Vec2(draw, (ImVec2){min.x + 12 + thumb_width + (toast.has_thumb ? 10 : 0), min.y + (height - size.y) * .5f}, 0xffffffff, text, NULL);
}

// ---- what an account may record in one game -----------------------------------
// Kills: 3 for an unverified account, 30 for a verified one, any number for a
// VIP member. Save That: none, 3, any number. -1 stands for any number.
#define KILLS_UNVERIFIED 3
#define KILLS_VERIFIED 30
#define SAVES_VERIFIED 3
static int kills_this_game, saves_this_game;
static bool kill_limit_told;
static int kill_limit(void) { return vip_member ? -1 : account_verified ? KILLS_VERIFIED : KILLS_UNVERIFIED; }
static int save_that_limit(void) { return vip_member ? -1 : account_verified ? SAVES_VERIFIED : 0; }
bool killcam_save_that_allowance(int* used, int* limit) {
  int most = save_that_limit();
  *used = saves_this_game;
  *limit = most < 0 ? 0 : most;
  return most != 0;
}

// ---- the full recording (VIP members): Start, Pause, Stop ----------------------
// Its controls open on the Recording hotkey, in a game, as the clan signals do:
// each button has a key, and can be clicked. They and the LIVE mark are drawn
// after the recorder has taken the frame, so neither is ever in a recording.
static struct {
  bool on, paused;     // paused: by the player
  bool held;           // no frames are being taken: paused, or between two games
  double started, held_since, skipped;
  bool menu, keys_held;
  double menu_since;
} full;
static double full_seconds(void) { return (full.held ? full.held_since : seconds_now()) - full.started - full.skipped; }
static void full_start(void) {
  if (full.on || !vip_member || !recording) return;
  char stamp[32];
  time_t at = time(NULL);
  struct tm* local = localtime(&at);
  if (local) strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local);
  else snprintf(stamp, sizeof(stamp), "%lld", (long long)at);
  full.on = true;
  full.paused = full.held = false;
  full.started = seconds_now();
  full.skipped = 0;
  lock();
  shared.full.on = true;
  shared.full.paused = shared.full.failed = false;
  shared.full.skipped = 0;
  shared.full.parts = 0;
  snprintf(shared.full.base, sizeof(shared.full.base), CLIP_FOLDER "/recording-%s", stamp);
  unlock();
  // Its parts are written by the worker: one line covers them all.
  { char parts[64]; snprintf(parts, sizeof(parts), "recording-%s*", stamp); killcam_clip_owner_set(parts); }
}
static void full_stop(const char* notice) {
  if (!full.on) return;
  full.on = full.paused = full.held = false;
  lock();
  shared.full.on = false;
  unlock();
  if (notice) show_notice(notice);
}
static void full_pause(void) {
  if (full.on) full.paused = !full.paused;
}
// Once per frame: pauses and what they add up to, and the ways a recording ends by itself.
static void full_update(tenv* env) {
  if (!full.on) return;
  double now = seconds_now();
  bool held = full.paused || !recording, failed;
  if (held && !full.held) {
    full.held = true;
    full.held_since = now;
  } else if (!held && full.held) {
    full.held = false;
    full.skipped += now - full.held_since;
  }
  lock();
  shared.full.paused = full.held;
  shared.full.skipped = full.skipped;
  failed = shared.full.failed;
  unlock();
  if (failed) full_stop("TEXT_RECORDING_FAILED");
  // It runs on through a death and the next game; leaving for the menu ends it.
  else if (env->usr->gdata.curr_screen != PLAYING || !env->usr->usrs.kill_cam || !vip_member) full_stop("TEXT_RECORDING_SAVED");
}
// The keys of the controls. A key they take stays theirs until it is let go, so
// that closing them does not hand the same press to another hotkey.
static void full_keys(tenv* env, bool connected) {
  user_settings* usrs = &env->usr->usrs;
  ui_social_capture_game_keyboard(false);
  bool busy = ui_social_game_keyboard_captured();
  if (!connected || !usrs->kill_cam) full.menu = false;
  if (full.menu) full.keys_held = true;
  else if (full.keys_held)
    full.keys_held = hotkey_binding_down(env, GLFW_KEY_ESCAPE) || hotkey_binding_down(env, usrs->record_hotkey.key) ||
                     hotkey_binding_down(env, GLFW_KEY_1) || hotkey_binding_down(env, GLFW_KEY_2) || hotkey_binding_down(env, GLFW_KEY_3);
  if (connected && usrs->kill_cam && !busy && hotkey_binding_pressed(env, usrs->record_hotkey.key)) {
    full.menu = !full.menu;
    full.menu_since = igGetTime();
  } else if (full.menu) {
    // Closed by ESC, or by itself a while after the last press.
    if (hotkey_binding_pressed(env, GLFW_KEY_ESCAPE) || igGetTime() - full.menu_since >= 8 || igGetTime() < full.menu_since) full.menu = false;
    else {
      int choice = hotkey_binding_pressed(env, GLFW_KEY_1) ? 1 : hotkey_binding_pressed(env, GLFW_KEY_2) ? 2 : hotkey_binding_pressed(env, GLFW_KEY_3) ? 3 : 0;
      if (choice == 1) full_start();
      if (choice == 2) full_pause();
      if (choice == 3) full_stop("TEXT_RECORDING_SAVED");
      // What the press did shows for a moment, then the controls close.
      if (choice) full.menu_since = igGetTime() - 5.5;
    }
  }
  ui_social_capture_game_keyboard(full.menu || full.keys_held);
  usrs->record_hotkey.active = full.on || full.menu;
}
// The VIP diamond, as the social windows draw it, on a draw list of its own.
static void draw_gem(ImDrawList* draw, ImVec2 pos, float size) {
#define GEM(gx, gy) (ImVec2){pos.x + size * (gx), pos.y + size * (gy)}
  ImVec2 gem[5] = {GEM(.27f, .14f), GEM(.73f, .14f), GEM(.97f, .42f), GEM(.5f, .94f), GEM(.03f, .42f)};
  ImVec2 crown[4] = {GEM(.27f, .14f), GEM(.73f, .14f), GEM(.97f, .42f), GEM(.03f, .42f)};
#undef GEM
  ImDrawList_AddConvexPolyFilled(draw, gem, 5, 0xfff2b02e);
  ImDrawList_AddConvexPolyFilled(draw, crown, 4, 0xffffdf8a);
}
// The red dot of the Streamers button blinking beside LIVE and the recording's
// length; two bars and PAUSED while no frames are taken. Returns its width;
// draw NULL only measures.
#define ICON_LIVE "\xF0\x9F\x94\xB4"
static float draw_full_status(ImDrawList* draw, ImVec2 at) {
  int seconds = (int)full_seconds();
  if (seconds < 0) seconds = 0;
  char text[64];
  const char* state = LocalizeText(full.held ? "TEXT_RECORDING_PAUSED" : "TEXT_RECORDING_LIVE");
  if (seconds >= 3600) snprintf(text, sizeof(text), "%s  %d:%02d:%02d", state, seconds / 3600, seconds / 60 % 60, seconds % 60);
  else snprintf(text, sizeof(text), "%s  %02d:%02d", state, seconds / 60, seconds % 60);
  ImVec2 icon, size;
  igCalcTextSize(&icon, ICON_LIVE, NULL, false, -1);
  igCalcTextSize(&size, text, NULL, false, -1);
  if (draw) {
    if (full.held) {
      float bar = icon.x * .22f, top = at.y + size.y * .2f, bottom = at.y + size.y * .8f, left = at.x + icon.x * .2f;
      ImDrawList_AddRectFilled(draw, (ImVec2){left, top}, (ImVec2){left + bar, bottom}, 0xff30a0ff, 1, 0);
      ImDrawList_AddRectFilled(draw, (ImVec2){left + bar * 1.9f, top}, (ImVec2){left + bar * 2.9f, bottom}, 0xff30a0ff, 1, 0);
    } else {
      ImDrawList_AddText_Vec2(draw, at, fmod(igGetTime(), 1.0) < .55 ? 0xffffffff : 0x38ffffff, ICON_LIVE, NULL);
    }
    ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + icon.x + 6, at.y}, full.held ? 0xff30a0ff : 0xffffffff, text, NULL);
  }
  return icon.x + 6 + size.x;
}
static void draw_full(tenv* env, bool connected, bool hidden) {
  if (!connected || hidden || (!full.menu && !full.on)) return;
  user_settings* usrs = &env->usr->usrs;
  ImGuiViewport* viewport = igGetMainViewport();
  ImDrawList* draw = imgui_late_draw_list();
  float line = igGetTextLineHeightWithSpacing();
  if (!full.menu) {
    // Recording with the controls closed: only the mark, at the bottom of the
    // screen above the version label, or above a clan event's goals when they
    // are shown there.
    float width = draw_full_status(NULL, (ImVec2){0, 0}), taken = ui_social_bottom_centre_top();
    float bottom = taken >= 0 ? viewport->Pos.y + taken - 6 : viewport->Pos.y + viewport->Size.y - 12;
    ImVec2 min = {viewport->Pos.x + (viewport->Size.x - width) * .5f - 12, bottom - line - 10}, max = {min.x + width + 24, bottom};
    ImDrawList_AddRectFilled(draw, min, max, 0xc01c1611, 6, 0);
    draw_full_status(draw, (ImVec2){min.x + 12, min.y + 5 + (line - igGetTextLineHeight()) * .5f});
    return;
  }
  // [1] Start  [2] Pause  [3] Stop, the title and the mark above them.
  bool can[3] = {vip_member && !full.on && recording, full.on, full.on};
  static const ImU32 colors[3] = {0xff50c850, 0xff30a0ff, 0xff5050f0};
  char labels[3][64];
  snprintf(labels[0], sizeof(labels[0]), "[1]  %s", LocalizeText("TEXT_RECORDING_START"));
  snprintf(labels[1], sizeof(labels[1]), "[2]  %s", LocalizeText(full.paused ? "TEXT_RECORDING_RESUME" : "TEXT_RECORDING_PAUSE"));
  snprintf(labels[2], sizeof(labels[2]), "[3]  %s", LocalizeText("TEXT_RECORDING_STOP"));
  const char* title = LocalizeText("TEXT_RECORDING_TITLE");
  const char* note = LocalizeText("TEXT_RECORDING_VIP_ONLY");
  char close_hint[96];
  tkeyboard_format_key(close_hint,sizeof(close_hint),LocalizeText("TEXT_RECORDING_CLOSE_HINT"),usrs->record_hotkey.key);
  ImVec2 size;
  float widths[3], buttons = 0, gap = 8, button_height = igGetFrameHeight() + 4, gem = igGetFontSize() * .9f;
  for (int i = 0; i < 3; i++) {
    igCalcTextSize(&size, labels[i], NULL, false, -1);
    widths[i] = size.x + 28;
    buttons += widths[i] + (i ? gap : 0);
  }
  igCalcTextSize(&size, title, NULL, false, -1);
  float head = size.x + (full.on ? 24 + draw_full_status(NULL, (ImVec2){0, 0}) : 0), width = buttons > head ? buttons : head;
  igCalcTextSize(&size, note, NULL, false, -1);
  float note_width = gem + 6 + size.x;
  if (!vip_member && note_width > width) width = note_width;
  igCalcTextSize(&size, close_hint, NULL, false, -1);
  if (size.x > width) width = size.x;
  float height = 10 + line + 6 + button_height + 8 + (vip_member ? 0 : line) + line + 6;
  ImVec2 min = {viewport->Pos.x + (viewport->Size.x - width) * .5f - 14, viewport->Pos.y + viewport->Size.y * .62f}, max = {min.x + width + 28, min.y + height};
  ImDrawList_AddRectFilled(draw, min, max, 0xe61c1611, 6, 0);
  ImDrawList_AddRect(draw, min, max, full.on && !full.held ? 0xff5050f0 : 0xffffc878, 6, 0, 1.5f);
  float y = min.y + 10;
  ImDrawList_AddText_Vec2(draw, (ImVec2){min.x + 14, y}, 0xffffc878, title, NULL);
  if (full.on) draw_full_status(draw, (ImVec2){max.x - 14 - draw_full_status(NULL, (ImVec2){0, 0}), y});
  y += line + 6;
  float x = min.x + 14 + (width - buttons) * .5f;
  for (int i = 0; i < 3; i++) {
    ImVec2 low = {x, y}, high = {x + widths[i], y + button_height};
    bool hovered = can[i] && igIsMouseHoveringRect(low, high, false);
    ImU32 color = colors[i];
    ImDrawList_AddRectFilled(draw, low, high, can[i] ? (color & 0x00ffffff) | (hovered ? 0x90000000u : 0x48000000u) : 0x18ffffff, 5, 0);
    ImDrawList_AddRect(draw, low, high, can[i] ? color : 0x40ffffff, 5, 0, 1.2f);
    igCalcTextSize(&size, labels[i], NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){x + (widths[i] - size.x) * .5f, y + (button_height - size.y) * .5f}, can[i] ? 0xffffffff : 0x70ffffff, labels[i], NULL);
    if (hovered && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) {
      if (i == 0) full_start();
      if (i == 1) full_pause();
      if (i == 2) full_stop("TEXT_RECORDING_SAVED");
      full.menu_since = igGetTime() - 5.5;
    }
    x += widths[i] + gap;
  }
  y += button_height + 8;
  if (!vip_member) {
    // Anyone may open the controls; only a VIP member's Start does something.
    draw_gem(draw, (ImVec2){min.x + 14, y + (igGetTextLineHeight() - gem) * .5f}, gem);
    ImDrawList_AddText_Vec2(draw, (ImVec2){min.x + 14 + gem + 6, y}, 0xffffdf8a, note, NULL);
    y += line;
  }
  ImDrawList_AddText_Vec2(draw, (ImVec2){min.x + 14, y}, 0x90ffffff, close_hint, NULL);
}

// Bordered settings card, same look as the Performance window's cards.
static const ImVec4 settings_heading_tint = {.42f, .84f, .8f, 1};
static void settings_card_begin(const char* id, const char* heading) {
  igPushStyleColor_Vec4(ImGuiCol_ChildBg, igGetStyle()->Colors[ImGuiCol_ChildBg]);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){16, 14}));
  ui_social_begin_child(id, (ImVec2){0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
  igTextColored(settings_heading_tint, "%s", heading);
  igSpacing();
}
static void settings_card_end(void) { igEndChild();igPopStyleVar(1);igPopStyleColor(1); }

static void draw_settings(tenv* env) {
  if (!settings_open) return;
  user_settings* usrs = &env->usr->usrs;
  ImGuiViewport* viewport = igGetMainViewport();
  ImGuiStyle theme_style = ui_social_theme_begin();
  // Fixed width, height follows the cards (they only know their height after a frame), kept centred.
  float window_width = fminf(1040, viewport->Size.x - 32);
  igSetNextWindowPos((ImVec2){viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f}, ImGuiCond_Always, (ImVec2){.5f, .5f});
  igSetNextWindowSizeConstraints((ImVec2){window_width, 0}, (ImVec2){window_width, viewport->Size.y - 32}, NULL, NULL);
  // Roomy like the Main menu background window: space between the edges and
  // what is inside, and between one row and the next.
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){20, 18}));
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){10, 10});
  igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding, (ImVec2){5, 5});
  if (settings_focus) {
    igSetNextWindowFocus();
    settings_focus = false;
  }
  if (igBegin("###killcam_settings", &settings_open, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
    ui_social_theme_background();
    bool changed = false;
    ImFont* bold = env->usr->imgui_data.regular_font_bold[usrs->ui_font_size];
    ImVec2 room, size;
    // Title and what it does, centred like the other themed windows.
    if (bold) igPushFont(bold, igGetFontSize() * 1.5f);
    const char* title = LocalizeText("TEXT_KILLCAM_TITLE");
    igGetContentRegionAvail(&room);igCalcTextSize(&size, title, NULL, false, -1);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));igTextUnformatted(title, NULL);
    if (bold) igPopFont();
    igPushTextWrapPos(0);
    igTextDisabled("%s", LocalizeText("TEXT_KILLCAM_ABOUT"));
    igPopTextWrapPos();
    bool supported = gpu_supported(env->ctx);
    if (!supported) igTextColored((ImVec4){1, .3f, .3f, 1}, "%s", LocalizeText("TEXT_KILLCAM_UNSUPPORTED"));
    igBeginDisabled(!supported);
    {
      const char* enable = LocalizeLabel("TEXT_KILLCAM_ENABLE");
      igGetContentRegionAvail(&room);igCalcTextSize(&size, enable, NULL, true, -1);
      float width = igGetFrameHeight() + igGetStyle()->ItemInnerSpacing.x + size.x;
      igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
      changed |= igCheckbox(enable, &usrs->kill_cam);
    }
    if (usrs->kill_cam) usrs->kill_cam_ever_enabled = true;
    igSpacing();
    // With recording off, everything it would use is greyed out, labels included.
    igBeginDisabled(!usrs->kill_cam);
    igGetContentRegionAvail(&room);
    bool settings_columns = igBeginTable("##recording_groups", room.x >= 850 ? 2 : 1, ImGuiTableFlags_SizingStretchSame, (ImVec2){0,0}, 0);
    if (settings_columns) { igTableNextRow(0,0); igTableSetColumnIndex(0); }
    settings_card_begin("##recording_card", LocalizeText("TEXT_KILLCAM_RECORDING"));
    const char* names[KILL_CAM_QUALITIES] = {LocalizeText("TEXT_KILLCAM_QUALITY_VERY_LOW"), LocalizeText("TEXT_KILLCAM_QUALITY_LOW"),
                                             LocalizeText("TEXT_KILLCAM_QUALITY_MEDIUM"), LocalizeText("TEXT_KILLCAM_QUALITY_HIGH"),
                                             LocalizeText("TEXT_KILLCAM_QUALITY_FULL")};
    // Labels on the left, their controls filling the right.
    if (igBeginTable("killcam_recording", 2, ImGuiTableFlags_None, (ImVec2){0, 0}, 0)) {
      igTableSetupColumn("label", ImGuiTableColumnFlags_WidthStretch, 1, 0);
      igTableSetupColumn("control", ImGuiTableColumnFlags_WidthStretch, 1.2f, 0);
#define ROW(text) igTableNextRow(0, 0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText(text), NULL);igTableSetColumnIndex(1);igSetNextItemWidth(-1)
      ROW("TEXT_KILLCAM_QUALITY");
      // Without VIP, a saved Full shows and records as High; the saved choice is kept for when VIP returns.
      int quality_shown = !vip_member && usrs->kill_cam_quality >= KILL_CAM_FULL ? KILL_CAM_HIGH : usrs->kill_cam_quality;
      push_cost(quality_cost(quality_shown));
      bool quality_open = igBeginCombo("##quality", names[quality_shown], 0);
      igPopStyleColor(7);
      if (quality_open) {
        // Each choice in its own colour, so the cost shows before picking.
        static const ImVec4 text[3] = {{.45f, 1, .55f, 1}, {1, .72f, .30f, 1}, {1, .42f, .42f, 1}};
        for (int q = 0; q < KILL_CAM_QUALITIES; q++) {
          bool locked = q >= KILL_CAM_FULL && !vip_member;
          ImVec2 at;
          igGetCursorScreenPos(&at);
          igPushStyleColor_Vec4(ImGuiCol_Text, text[quality_cost(q)]);
          if (igSelectable_Bool(names[q], q == quality_shown, locked ? ImGuiSelectableFlags_Disabled : 0, (ImVec2){0, 0})) {
            usrs->kill_cam_quality = q;
            changed = true;
          }
          igPopStyleColor(1);
          if (q >= KILL_CAM_FULL) {
            // The VIP choice wears the diamond, on the right of its line.
            ImVec2 room;
            igGetContentRegionAvail(&room);
            float gem = igGetFontSize();
            ui_social_vip_icon(at.x + room.x - gem - 2, at.y + (igGetTextLineHeight() - gem) * .5f, gem, 1);
            if (locked && igIsMouseHoveringRect(at, (ImVec2){at.x + room.x, at.y + igGetTextLineHeight()}, true)) igSetTooltip("%s", LocalizeText("TEXT_VIP_REQUIRED_QUALITY"));
          }
        }
        igEndCombo();
      }
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_QUALITY_HINT"));
      // Up to the screen's rate, and to 60 without VIP. A higher saved rate is
      // kept, shown and recorded at the limit, for when VIP returns.
      int fastest = refresh_rate();
      if (vip_rate_cap() && fastest > vip_rate_cap()) fastest = vip_rate_cap();
      int rate_shown = usrs->kill_cam_fps > fastest ? fastest : usrs->kill_cam_fps;
      ROW("TEXT_KILLCAM_FPS");
      push_cost(rate_cost(rate_shown));
      if (igSliderInt("##fps", &rate_shown, 10, fastest, LocalizeText("TEXT_KILLCAM_FPS_VALUE"), ImGuiSliderFlags_AlwaysClamp)) {
        usrs->kill_cam_fps = rate_shown;
        changed = true;
      }
      igPopStyleColor(7);
      {
        // The diamond sits on the slider itself, at its fast end: the level that raises the cap next.
        ImVec2 low, high;
        igGetItemRectMin(&low);
        igGetItemRectMax(&high);
        float gem = igGetFontSize() * .85f;
        int next = vip_next_level(vip_rate_caps);
        ui_social_vip_icon(high.x - gem - 6, low.y + (high.y - low.y - gem) * .5f, gem, vip_tier_icon(next));
        if (igIsItemHovered(0)) {
          char tip[512], more[128] = "";
          if (next && vip_rate_caps[next]) snprintf(more, sizeof(more), LocalizeText("TEXT_VIP_NEXT_FPS"), vip_rate_caps[next], ui_social_vip_level_name(next));
          else if (next) snprintf(more, sizeof(more), LocalizeText("TEXT_VIP_NEXT_FPS_ANY"), ui_social_vip_level_name(next));
          snprintf(tip, sizeof(tip), "%s%s%s", LocalizeText(vip_member ? "TEXT_KILLCAM_FPS_HINT" : "TEXT_VIP_REQUIRED_FPS"), more[0] ? "\n" : "", more);
          igSetTooltip("%s", tip);
        }
      }
      {
        // Record Audio: whose sound goes into the clips.
        static const char* const targets[AUDIO_TARGETS] = {"TEXT_KILLCAM_AUDIO_OFF", "TEXT_KILLCAM_AUDIO_GAME", "TEXT_KILLCAM_AUDIO_SYSTEM", "TEXT_KILLCAM_AUDIO_EVERYTHING"};
        if (usrs->kill_cam_audio < AUDIO_OFF || usrs->kill_cam_audio >= AUDIO_TARGETS) usrs->kill_cam_audio = AUDIO_OFF;
        ROW("TEXT_KILLCAM_AUDIO");
        bool audio_open = igBeginCombo("##record_audio", LocalizeText(targets[usrs->kill_cam_audio]), 0);
        if (!audio_open && igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_AUDIO_HINT"));
        if (audio_open) {
          for (int i = 0; i < AUDIO_TARGETS; i++) {
            if (igSelectable_Bool(LocalizeText(targets[i]), i == usrs->kill_cam_audio, 0, (ImVec2){0, 0})) {
              usrs->kill_cam_audio = i;
              changed = true;
            }
            char hint[40];
            snprintf(hint, sizeof(hint), "%s_HINT", targets[i]);
            if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(hint));
          }
          igEndCombo();
        }
        // What came of it, when it is not what was asked for.
        int state = audio_capture_state();
        const char* trouble = state == AUDIO_STATE_FAILED ? "TEXT_KILLCAM_AUDIO_FAILED" : state == AUDIO_STATE_ALL_INSTEAD ? "TEXT_KILLCAM_AUDIO_ALL_INSTEAD" : NULL;
        if (trouble) {
          igPushTextWrapPos(0);
          igTextColored((ImVec4){1, .65f, .25f, 1}, "%s", LocalizeText(trouble));
          igPopTextWrapPos();
        }
      }
      ROW("TEXT_KILLCAM_RECORD_LASER");
      changed |= igCheckbox("##record_laser", &usrs->kill_cam_record_laser);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_RECORD_LASER_HINT"));
      ROW("TEXT_KILLCAM_RECORD_CROSSHAIR");
      changed |= igCheckbox("##record_crosshair", &usrs->kill_cam_record_crosshair);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_RECORD_CROSSHAIR_HINT"));
      ROW("TEXT_RECORDING_CAPTURE_CURSOR");
      changed |= igCheckbox("##record_cursor",&usrs->recording_capture_cursor);
      if(!ui_settings_seen("RECORDING_CAPTURE_CURSOR")){ImVec2 low;igGetItemRectMax(&low);ui_settings_new_bubble_for(low.x+8,low.y-igGetFrameHeight(),igGetFrameHeight(), "RECORDING_CAPTURE_CURSOR");}
      if(igIsItemClicked(0))ui_settings_mark_seen("RECORDING_CAPTURE_CURSOR");
      igBeginDisabled(!vip_member);
      ROW("TEXT_RECORDING_OVERWRITE_NICK");
      changed |= igCheckbox("##record_custom_nick", &usrs->recording_custom_nick);
      igSameLine(0, 8);
      igSetNextItemWidth(-1);
      igBeginDisabled(!usrs->recording_custom_nick);
      changed |= igInputText("##record_nick", usrs->recording_nick, sizeof(usrs->recording_nick), 0, NULL, NULL);
      igEndDisabled();
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_RECORDING_NICK_HINT"));
      ROW("TEXT_RECORDING_OVERWRITE_SKIN");
      changed |= igCheckbox("##record_custom_skin",&usrs->recording_custom_skin);
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RECORDING_SKIN_HINT"));
      igSameLine(0, 8);
      igBeginDisabled(!usrs->recording_custom_skin);
      char skin_label[120];snprintf(skin_label,sizeof(skin_label),"%s###record_skin_pick",usrs->recording_skin_name[0]?usrs->recording_skin_name:LocalizeText("TEXT_RECORDING_SKIN_SELECT"));
      if(igButton(skin_label,(ImVec2){-1,0}))igOpenPopup_Str(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),0);
      igEndDisabled();
      changed |= ui_skin_editor_saved_picker_ex(env,usrs->recording_skin_name,sizeof(usrs->recording_skin_name),usrs->recording_skin_code,sizeof(usrs->recording_skin_code),&usrs->recording_skin_default,&usrs->recording_skin_accessory);
      igEndDisabled();
      igEndTable();
      if(!vip_member)igTextDisabled("\xF0\x9F\x92\x8E %s",LocalizeText("TEXT_RECORDING_IDENTITY_VIP"));
    }
    settings_card_end();
    if (settings_columns) igTableNextColumn();
    else igSpacing();
    settings_card_begin("##clips_card", LocalizeText("TEXT_KILLCAM_CLIPS"));
    if (igBeginTable("##recording_clips", 2, ImGuiTableFlags_None, (ImVec2){0,0}, 0)) {
      igTableSetupColumn("label", ImGuiTableColumnFlags_WidthStretch, 1, 0);
      igTableSetupColumn("control", ImGuiTableColumnFlags_WidthStretch, 1.2f, 0);
      ROW("TEXT_KILLCAM_BEFORE");
      changed |= igSliderInt("##before", &usrs->kill_cam_before, 1, 20, LocalizeText("TEXT_KILLCAM_SECONDS"), ImGuiSliderFlags_AlwaysClamp);
      ROW("TEXT_KILLCAM_AFTER");
      changed |= igSliderInt("##after", &usrs->kill_cam_after, 1, 10, LocalizeText("TEXT_KILLCAM_SECONDS"), ImGuiSliderFlags_AlwaysClamp);
      ROW("TEXT_KILLCAM_MIN_SCORE");
      if (igInputInt("##min_score", &usrs->kill_cam_min_score, 500, 5000, 0)) {
        if (usrs->kill_cam_min_score < 0) usrs->kill_cam_min_score = 0;
        if (usrs->kill_cam_min_score > 10000000) usrs->kill_cam_min_score = 10000000;
        changed = true;
      }
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_MIN_SCORE_HINT"));
      ROW("TEXT_KILLCAM_INVALID_KILLS");
      changed |= igCheckbox("##invalid_kills", &usrs->kill_cam_invalid_kills);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_INVALID_KILLS_HINT"));
      {
        // Save That: how far back its hotkey reaches. New, so it wears the bubble until touched.
        igTableNextRow(0, 0);
        igTableSetColumnIndex(0);
        igAlignTextToFramePadding();
        ImVec2 line;
        igGetCursorScreenPos(&line);
        igTextUnformatted(LocalizeText("TEXT_KILLCAM_SAVE_THAT"), NULL);
        bool unseen = !ui_settings_seen("KILLCAM_SAVE_THAT");
        if (unseen) {
          ImVec2 at;
          igSameLine(0, 6);
          igGetCursorScreenPos(&at);
          igDummy((ImVec2){ui_settings_new_bubble_for(at.x, line.y, igGetFrameHeight(), "KILLCAM_SAVE_THAT"), 1});
        }
        igTableSetColumnIndex(1);
        igSetNextItemWidth(-1);
        int longest = save_that_max(), shown = save_that_length(usrs);
        // Save That is for verified accounts: greyed out for the others.
        igBeginDisabled(!save_that_limit());
        if (igSliderInt("##save_that", &shown, 5, longest, LocalizeText("TEXT_KILLCAM_SECONDS"), ImGuiSliderFlags_AlwaysClamp)) {
          usrs->save_that_seconds = shown;
          changed = true;
        }
        igEndDisabled();
        if (unseen && igIsItemActivated()) ui_settings_mark_seen("KILLCAM_SAVE_THAT");
        ImVec2 low, high;
        igGetItemRectMin(&low);
        igGetItemRectMax(&high);
        float gem = igGetFontSize() * .85f;
        // The level that reaches further back next (unverified accounts first need verifying, VIP is the next step).
        int next = vip_next_level(save_that_reach);
        ui_social_vip_icon(high.x - gem - 6, low.y + (high.y - low.y - gem) * .5f, gem, vip_tier_icon(next));
        if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
          char key[32];tkeyboard_binding_name(usrs->save_that_hotkey.key,key,sizeof(key));
          char tip[768], more[128] = "";
          snprintf(tip, sizeof(tip), LocalizeText("TEXT_KILLCAM_SAVE_THAT_HINT"), key);
          if (next) snprintf(more, sizeof(more), LocalizeText("TEXT_VIP_NEXT_SAVE_THAT"), save_that_reach[next], ui_social_vip_level_name(next));
          if (more[0]) {size_t used = strlen(tip); snprintf(tip + used, sizeof(tip) - used, "\n%s", more);}
          igSetTooltip("%s", tip);
        }
      }
      {
        // What this account may record in one game, and the full recording:
        // each is more for a VIP member, so each wears the diamond.
        char key[32], kills[64], saves[64], whole[128];tkeyboard_binding_name(usrs->record_hotkey.key,key,sizeof(key));
        if (kill_limit() < 0) snprintf(kills, sizeof(kills), "%s", LocalizeText("TEXT_KILLCAM_UNLIMITED"));
        else snprintf(kills, sizeof(kills), LocalizeText("TEXT_KILLCAM_PER_GAME"), kill_limit());
        if (save_that_limit() < 0) snprintf(saves, sizeof(saves), "%s", LocalizeText("TEXT_KILLCAM_UNLIMITED"));
        else if (!save_that_limit()) snprintf(saves, sizeof(saves), "%s", LocalizeText("TEXT_KILLCAM_VERIFIED_ONLY"));
        else snprintf(saves, sizeof(saves), LocalizeText("TEXT_KILLCAM_PER_GAME"), save_that_limit());
        if (vip_member) snprintf(whole, sizeof(whole), LocalizeText("TEXT_RECORDING_SETTING_VIP"), key);
        else snprintf(whole, sizeof(whole), "%s", LocalizeText("TEXT_RECORDING_SETTING_LOCKED"));
        const char* labels[3] = {"TEXT_KILLCAM_KILL_LIMIT", "TEXT_KILLCAM_SAVE_LIMIT", "TEXT_RECORDING_TITLE"};
        const char* values[3] = {kills, saves, whole};
        const char* hints[3] = {"TEXT_KILLCAM_KILL_LIMIT_HINT", "TEXT_KILLCAM_SAVE_LIMIT_HINT", "TEXT_RECORDING_SETTING_HINT"};
        bool best[3] = {kill_limit() < 0, save_that_limit() < 0, vip_member};
        for (int i = 0; i < 3; i++) {
          ROW(labels[i]);
          ImVec2 at, room;
          igGetCursorScreenPos(&at);
          igGetContentRegionAvail(&room);
          igAlignTextToFramePadding();
          igTextColored(best[i] ? (ImVec4){.45f, 1, .55f, 1} : (ImVec4){1, .72f, .30f, 1}, "%s", values[i]);
          float gem = igGetFontSize() * .85f;
          ui_social_vip_icon(at.x + room.x - gem - 6, at.y + (igGetFrameHeight() - gem) * .5f, gem, 1);
          if (igIsMouseHoveringRect(at, (ImVec2){at.x + room.x, at.y + igGetFrameHeight()}, true)) {
            if (i == 2) igSetTooltip(LocalizeText(hints[i]), key);
            else igSetTooltip("%s", LocalizeText(hints[i]));
          }
        }
      }
      ROW("TEXT_KILLCAM_SAVE_ALL");
      changed |= igCheckbox("##save_all", &usrs->kill_cam_save_all);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_SAVE_ALL_HINT"));
      igBeginDisabled(usrs->kill_cam_save_all);
      ROW("TEXT_KILLCAM_SHOW_POPUP");
      changed |= igCheckbox("##show_popup", &usrs->kill_cam_popup);
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_SHOW_POPUP_HINT"));
      igEndDisabled();
#undef ROW
      igEndTable();
    }
    settings_card_end();
    igEndDisabled();
    igEndDisabled();
    if (settings_columns) igEndTable();
    // Clips folder and Close, centred.
    igSpacing();
#ifdef __ANDROID__
    int buttons = 1; // no file explorer on a phone: Close alone
#else
    int buttons = 2;
#endif
    float gap = igGetStyle()->ItemSpacing.x;
    igGetContentRegionAvail(&room);
    float button = fminf(200, (room.x - gap * (buttons - 1)) / buttons), row = button * buttons + gap * (buttons - 1);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - row) * .5f));
#ifndef __ANDROID__
    if (icon_button("##open_clip_folder", ICON_FOLDER, 0xff4cc8ff, LocalizeText("TEXT_KILLCAM_OPEN_FOLDER"), button)) open_clip_folder();
    igSameLine(0, gap);
#endif
    if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){button, 0})) settings_open = false;
    if (igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && igIsKeyPressed_Bool(ImGuiKey_Escape, false)) settings_open = false;
    if (changed) save_user_settings(usrs);
  }
  igEnd();
  igPopStyleVar(3);
  ui_social_theme_end(theme_style);
}

// Closing Clips this Session: what was not saved is deleted, and the list starts over.
static void finish_review(void) {
  lock();
  for (int i = 0; i < shared.clip_count; i++)
    if (!shared.clips[i].saved) delete_clip(&shared.clips[i]);
  shared.clip_count = 0;
  unlock();
  clips_open = false;
}

// For unverified accounts: an orange info mark that explains the watermark
// when the pointer is on it, followed by the rest of the line.
static void watermark_notice(void) {
  if (account_verified) return;
  igTextColored((ImVec4){1, .65f, .25f, 1}, "%s", ICON_INFO);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_WATERMARK_HINT"));
  igSameLine(0, 8);
}

// Blocks everything behind it until it is closed.
static void draw_clips(tenv* env) {
  if (!clips_open) return;
  user_settings* usrs = &env->usr->usrs;
  ImGuiViewport* viewport = igGetMainViewport();
  const char* title = LocalizeLabel("TEXT_KILLCAM_SESSION_TITLE");
  if (!igIsPopupOpen_Str(title, 0)) igOpenPopup_Str(title, 0);
  igSetNextWindowPos((ImVec2){viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){660, fminf(520, viewport->Size.y - 80)}, ImGuiCond_Appearing);
  bool open = true;
  if (igBeginPopupModal(title, &open, ImGuiWindowFlags_NoSavedSettings)) {
    watermark_notice();
    // Wraps to the window instead of running off its edge.
    igPushTextWrapPos(0);
    igTextDisabled("%s", LocalizeText("TEXT_KILLCAM_SESSION_HINT"));
    igPopTextWrapPos();
    igSpacing();
    const float row = 62, footer = igGetFrameHeightWithSpacing() * 2 + 8;
    bool save_all = false, delete_all = false;int delete_one=-1;static int pending_delete=-1;
    char play[260] = "";
    lock();
    if (igBeginTable("killcam_clips", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerH, (ImVec2){0, -footer}, 0)) {
      igTableSetupColumn("picture", ImGuiTableColumnFlags_WidthFixed, 100, 0);
      igTableSetupColumn("details", ImGuiTableColumnFlags_WidthStretch, 0, 0);
      igTableSetupColumn("actions", ImGuiTableColumnFlags_WidthFixed, 190, 0);
      int shown = 0;
      for (int i = 0; i < shared.clip_count; i++) {
        kill_clip* clip = &shared.clips[i];
        if (clip->removed) continue;
        shown++;
        igPushID_Int(i);
        igTableNextRow(0, row);
        igTableSetColumnIndex(0);
        ImVec2 at;
        igGetCursorScreenPos(&at);
        bool watched=!strcmp(clip->path,session_just_watched);
        if(watched)igTableSetBgColor(ImGuiTableBgTarget_RowBg1,0x60a05a28,-1);
        // The whole row plays the clip; the buttons stay clickable on top of it.
        if (igSelectable_Bool("##play", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_NoAutoClosePopups, (ImVec2){0, row}))
          snprintf(play, sizeof(play), "%s", clip->path);
        bool hovered = igIsItemHovered(0);
        if(hovered)ui_clip_preview_hover(clip->path,NULL);
        ImVec2 picture = {at.x, at.y + 4};
        if (clip->has_thumb) draw_thumb(igGetWindowDrawList(), clip->thumb, picture, 96, 54);
        else ImDrawList_AddRectFilled(igGetWindowDrawList(), picture, (ImVec2){picture.x + 96, picture.y + 54}, 0xff202020, 0, 0);
        if (hovered) draw_play_mark(igGetWindowDrawList(), picture, 96, 54);
        igTableSetColumnIndex(1);
        char stamp[32] = "";
        struct tm* local = localtime(&clip->at);
        if (local) strftime(stamp, sizeof(stamp), "%H:%M:%S", local);
        igSetCursorPosY(igGetCursorPosY() + 8);
        if (clip->kills) igText(LocalizeText("TEXT_KILLCAM_CLIP_LINE"), clip->score, clip->kills);
        else igTextUnformatted(LocalizeText("TEXT_KILLCAM_MANUAL_LINE"), NULL);
        igTextDisabled(LocalizeText("TEXT_KILLCAM_CLIP_DETAILS"), stamp, clip->seconds);
        if(watched)just_watched_badge();
        igTableSetColumnIndex(2);
        igSetCursorPosY(igGetCursorPosY() + (row - igGetFrameHeight()) * .5f);
        igBeginDisabled(clip->saved);
        push_green();
        if (igButton(clip->saved ? LocalizeLabel("TEXT_KILLCAM_SAVED") : LocalizeLabel("TEXT_SAVE_1509F561"), (ImVec2){86, 0}) && !save_clip(clip))
          ui_social_notify(LocalizeText("TEXT_CLIP_LOCAL_SAVE_FAILED"), true);
        igPopStyleColor(3);
        igEndDisabled();
        igSameLine(100, -1);
        push_red();
        if (icon_action(ICON_TRASH "##clip_delete", LocalizeText("TEXT_DELETE_E2D0A549"))) delete_one=i;
        igPopStyleColor(3);
        igPopID();
      }
      if (!shown) {
        igTableNextRow(0, 0);
        igTableSetColumnIndex(1);
        igTextDisabled("%s", LocalizeText("TEXT_KILLCAM_NO_CLIPS"));
      }
      igEndTable();
    }
    push_green();
    if (igButton(LocalizeLabel("TEXT_KILLCAM_SAVE_ALL_NOW"), (ImVec2){0, 0})) save_all = true;
    igPopStyleColor(3);
    igSameLine(0, -1);
    push_red();
    if (igButton(LocalizeLabel("TEXT_DELETE_ALL_EF85AFA1"), (ImVec2){0, 0})) delete_all = true;
    igPopStyleColor(3);
    if(delete_one>=0)pending_delete=delete_one;else if(delete_all)pending_delete=-1;
    bool deleting=ui_clip_delete_confirm("###session_clip_delete",delete_all||delete_one>=0,LocalizeText(delete_all||pending_delete<0?"TEXT_CLIP_DELETE_BATCH":"TEXT_CLIP_DELETE_LOCAL"));
    for (int i = 0; i < shared.clip_count; i++) {
      if (save_all) save_clip(&shared.clips[i]);
      if (deleting&&(pending_delete<0||pending_delete==i)) delete_clip(&shared.clips[i]);
    }
    unlock();
    if (play[0]) play_clip(play, LocalizeText("TEXT_KILLCAM_SESSION_TITLE"), PLAYER_OF_SESSION);
    clip_player_window(PLAYER_OF_SESSION);
#ifndef __ANDROID__
    igSameLine(0, -1);
    folder_button(); // no file explorer on a phone
#else
    (void)folder_button;
#endif
    igSameLine(0, -1);
    ImVec2 room;
    igGetContentRegionAvail(&room);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - 100));
    if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){100, 0})) open = false;
    bool hide = !usrs->kill_cam_popup;
    if (igCheckbox(LocalizeLabel("TEXT_KILLCAM_DONT_SHOW"), &hide)) {
      usrs->kill_cam_popup = !hide;
      save_user_settings(usrs);
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_DONT_SHOW_HINT"));
    if (!open) igCloseCurrentPopup();
    igEndPopup();
  }
  if (!open) finish_review();
}

// A day as its folder is named: Today, Yesterday, or dd/mm/yyyy.
static void day_name(int day, char* out, size_t size) {
  time_t now = time(NULL);
  struct tm* local = localtime(&now);
  if (local) {
    struct tm at = *local;
    if (day == (at.tm_year + 1900) * 10000 + (at.tm_mon + 1) * 100 + at.tm_mday) {
      snprintf(out, size, "%s", LocalizeText("TEXT_TODAY_2B065C7C"));
      return;
    }
    // The day before, whatever the month or the clock change.
    at.tm_mday--;
    at.tm_hour = 12;
    at.tm_isdst = -1;
    if (mktime(&at) != (time_t)-1 && day == (at.tm_year + 1900) * 10000 + (at.tm_mon + 1) * 100 + at.tm_mday) {
      snprintf(out, size, "%s", LocalizeText("TEXT_KILLCAM_YESTERDAY"));
      return;
    }
  }
  snprintf(out, size, "%02d/%02d/%04d", day % 100, day / 100 % 100, day / 10000);
}
// The name with the number of clips behind it: Today (5 Clips).
static void day_label(const clip_day* day, char* out, size_t size) {
  char name[48];
  day_name(day->day, name, sizeof(name));
  if (day->count == 1) snprintf(out, size, LocalizeText("TEXT_KILLCAM_FOLDER_LABEL_ONE"), name);
  else snprintf(out, size, LocalizeText("TEXT_KILLCAM_FOLDER_LABEL"), name, day->count);
}
// A big folder: the back with its tab, and the front a little lower.
static void draw_folder(ImDrawList* draw, ImVec2 pos, float width, float height, bool lit) {
  ImU32 back = lit ? 0xff3fb4f0 : 0xff2a9ee0, front = lit ? 0xff78dcff : 0xff58ccff;
  ImDrawList_AddRectFilled(draw, pos, (ImVec2){pos.x + width * .44f, pos.y + height * .34f}, back, 6, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){pos.x, pos.y + height * .14f}, (ImVec2){pos.x + width, pos.y + height}, back, 6, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){pos.x, pos.y + height * .28f}, (ImVec2){pos.x + width, pos.y + height}, front, 6, 0);
  ImDrawList_AddLine(draw, (ImVec2){pos.x + 6, pos.y + height * .28f + 1}, (ImVec2){pos.x + width - 6, pos.y + height * .28f + 1}, 0x50ffffff, 1);
}
// My Clips, the folders: one per day, each with a small checkbox to select it.
static void draw_saved_folders(const user_settings* usrs, float footer) {
  const float zoom = 1 + usrs->clip_folder_zoom * .25f, icon_w = 104 * zoom, icon_h = 80 * zoom, pad = 10;
  ImGuiStyle* style = igGetStyle();
  ImVec2 sample;
  igCalcTextSize(&sample, "00/00/0000 (0000 Clips)", NULL, false, -1);
  const float minimum_cell_w = fmaxf(icon_w, sample.x) + pad * 2, cell_h = pad + icon_h + 6 + igGetTextLineHeight() + pad;
  if (igBeginChild_Str("killcam_folders", (ImVec2){0, -footer}, ImGuiChildFlags_Borders, 0)) {
    ImVec2 room, origin;
    igGetContentRegionAvail(&room);
    igGetCursorPos(&origin);
    int columns = (int)((room.x + style->ItemSpacing.x) / (minimum_cell_w + style->ItemSpacing.x));
    if (columns < 1) columns = 1;
    const float cell_w=fmaxf(1,(room.x-style->ItemSpacing.x*(columns-1))/columns);
    ImDrawList* draw = igGetWindowDrawList();
    // Favorites first, pinned: a gold folder with a star, holding the starred clips of every day.
    int starred = favorites_present(), shift = starred ? 1 : 0;
    if (starred) {
      ImVec2 at;
      igSetCursorPos(origin);
      igGetCursorScreenPos(&at);
      if (igInvisibleButton("##favorites_folder", (ImVec2){cell_w, cell_h}, 0)) open_day = FAVORITES_DAY;
      bool hovered = igIsItemHovered(0);
      ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + cell_w, at.y + cell_h}, hovered ? 0x3040d0ff : 0x1840d0ff, 6, 0);
      ImDrawList_AddRect(draw, at, (ImVec2){at.x + cell_w, at.y + cell_h}, 0x8040d0ff, 6, 0, 1.5f);
      ImVec2 icon = {at.x + (cell_w - icon_w) * .5f, at.y + pad};
      draw_folder(draw, icon, icon_w, icon_h, hovered);
      float star = icon_h * .5f;
      ImDrawList_AddText_FontPtr(draw, igGetFont(), star, (ImVec2){icon.x + (icon_w - star) * .5f, icon.y + icon_h * .38f}, 0xff40d0ff, ICON_STAR, NULL, 0, NULL);
      char label[96];
      ImVec2 size;
      snprintf(label, sizeof(label), "%s (%d)", LocalizeText("TEXT_CLIP_FAVORITES"), starred);
      igCalcTextSize(&size, label, NULL, false, -1);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + (cell_w - size.x) * .5f, at.y + pad + icon_h + 6}, 0xff40d0ff, label, NULL);
    }
    for (int i = 0; i < day_count; i++) {
      clip_day* day = &days[i];
      int cell = i + shift;
      igPushID_Int(day->day);
      igSetCursorPos((ImVec2){origin.x + (cell % columns) * (cell_w + style->ItemSpacing.x), origin.y + (cell / columns) * (cell_h + style->ItemSpacing.y)});
      ImVec2 at;
      igGetCursorScreenPos(&at);
      // The checkbox lies on the folder's cell and takes its own clicks.
      igSetNextItemAllowOverlap();
      if (igInvisibleButton("##folder", (ImVec2){cell_w, cell_h}, 0)) open_day = day->day;
      bool hovered = igIsItemHovered(0);
      if (hovered || day->selected)
        ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + cell_w, at.y + cell_h}, day->selected ? 0x40ffb060 : 0x20ffffff, 6, 0);
      if (day->selected) ImDrawList_AddRect(draw, at, (ImVec2){at.x + cell_w, at.y + cell_h}, 0xc0ffb060, 6, 0, 1.5f);
      draw_folder(draw, (ImVec2){at.x + (cell_w - icon_w) * .5f, at.y + pad}, icon_w, icon_h, hovered);
      char label[96];
      ImVec2 size;
      day_label(day, label, sizeof(label));
      igCalcTextSize(&size, label, NULL, false, -1);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + (cell_w - size.x) * .5f, at.y + pad + icon_h + 6}, igGetColorU32_Col(ImGuiCol_Text, 1), label, NULL);
      igSetCursorScreenPos((ImVec2){at.x + 5, at.y + 5});
      igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){1, 1});
      igCheckbox("##select", &day->selected);
      igPopStyleVar(1);
      igPopID();
    }
    // The cells were placed by hand: tell the window how far they reach.
    if (day_count) {
      igSetCursorPos((ImVec2){origin.x, origin.y + ((day_count + shift - 1) / columns + 1) * (cell_h + style->ItemSpacing.y) - style->ItemSpacing.y});
      igDummy((ImVec2){0, 0});
    } else {
      igTextDisabled("%s", LocalizeText("TEXT_KILLCAM_NO_CLIPS"));
    }
  }
  igEndChild();
}
// A saved clip renamed (the title typed over it): the file itself, in the clips folder, keeping ".avi". Letters,
// digits, spaces and - _ . ( ) only; false when the name is taken or the file cannot be moved.
static bool rename_saved(const saved_clip* clip, const char* title) {
  char clean[80]; size_t n = 0;
  for (const char* c = title; *c && n + 1 < sizeof(clean); c++) {
    unsigned char ch = (unsigned char) *c;
    if (ch >= 32 && ch < 127 && !strchr("\\/:*?\"<>|", ch)) clean[n++] = (char) ch;
  }
  while (n && (clean[n - 1] == ' ' || clean[n - 1] == '.')) n--;
  clean[n] = 0;
  if (!n) return false;
  char from[300], to[300];
  snprintf(from, sizeof(from), CLIP_FOLDER "/%s", clip->name);
  snprintf(to, sizeof(to), CLIP_FOLDER "/%s.avi", clean);
  if (!strcmp(from, to)) return true;
#ifdef _WIN32
  bool moved = MoveFileA(from, to) != 0;
#else
  bool moved = rename(from, to) == 0;
#endif
  // Open in the player: it follows the file; a favorite stays one.
  if (moved) {
    clip_player_moved(from, to);
    if (favorite_index(clip->name) >= 0) {
      char renamed[96];
      snprintf(renamed, sizeof(renamed), "%s.avi", clean);
      set_favorite(clip->name, false);
      set_favorite(renamed, true);
    }
    // The renamed file stays its account's.
    char renamed[96];
    snprintf(renamed, sizeof(renamed), "%s.avi", clean);
    unsigned owner = owner_of(clip->name);
    owner_put(clip->name, 0);
    owner_put(renamed, owner);
    owners_store();
  }
  return moved;
}
// Explorer, with the clip's file selected.
static void show_in_explorer(const saved_clip* clip) {
#ifdef _WIN32
  char relative[300], full[MAX_PATH], arguments[MAX_PATH + 16];
  snprintf(relative, sizeof(relative), CLIP_FOLDER "\\%s", clip->name);
  if (!GetFullPathNameA(relative, sizeof(full), full, NULL)) return;
  snprintf(arguments, sizeof(arguments), "/select,\"%s\"", full);
  ShellExecuteA(NULL, "open", "explorer.exe", arguments, NULL, SW_SHOWNORMAL);
#else
  (void) clip;
#endif
}
// Upload to the Clip Repository: a title, who sees it (Public, Unlisted, Private), then the copy is made and sent,
// with its progress here. One upload at a time; the dialog can close while it goes on.
static char upload_clip[300], upload_title[84];
static int upload_visibility, upload_score;
static bool upload_anonymous;
static bool upload_open;
static void open_upload(const char* path, const char* title, int score) {
  snprintf(upload_clip, sizeof(upload_clip), "%s", path);
  snprintf(upload_title, sizeof(upload_title), "%s", title);
  upload_score = score, upload_visibility = 0, upload_open = true;
  upload_anonymous = false;
  clip_upload_clear();
}
static void draw_upload_dialog(void) {
  char title[96];
  snprintf(title, sizeof(title), "%s###clip_upload", LocalizeText("TEXT_CLIP_UPLOAD_TITLE"));
  // Opened here, where it is drawn (the button that asks is inside a table row, under other IDs).
  if (upload_open && !igIsPopupOpen_Str(title, 0)) { igOpenPopup_Str(title, ImGuiPopupFlags_None); }
  if (!ui_glow_popup_begin(title, ImGuiWindowFlags_AlwaysAutoResize)) { upload_open = false; return; }
  upload_open = false;
  clip_upload_status st;
  clip_upload_get_for(upload_clip,&st);
  bool mine = !strcmp(st.clip, upload_clip), busy = st.stage == CLIP_UPLOAD_ENCODING || st.stage == CLIP_UPLOAD_SENDING || st.stage==CLIP_UPLOAD_QUEUED;
  bool signed_in = ui_social_token()[0] != 0, verified = ui_social_verified_state() == 1, vip = ui_social_vip_state() == 1;
  float width = igGetFontSize() * 24;
  igPushTextWrapPos(igGetCursorPosX() + width);
  if (mine && st.stage == CLIP_UPLOAD_DONE) {
    ui_glow_popup_text(LocalizeText("TEXT_CLIP_UPLOAD_DONE"), (ImVec4){.4f, .9f, .5f, 1});
    int pressed = ui_glow_popup_buttons(GLOW_KEY("TEXT_CLIP_UPLOAD_OPEN"), 2, true, GLOW_KEY("TEXT_CLOSE_7D9EB7AC"));
    if (pressed == 1) ui_clip_open(st.key);
    if (pressed) { clip_upload_clear(); igCloseCurrentPopup(); }
  } else if (mine && busy) {
    char line[96];
    snprintf(line, sizeof(line), LocalizeText(st.stage==CLIP_UPLOAD_QUEUED?"TEXT_UPLOAD_QUEUE_POSITION":st.stage == CLIP_UPLOAD_ENCODING ? "TEXT_CLIP_UPLOADING" : "TEXT_CLIP_SENDING"), st.stage==CLIP_UPLOAD_QUEUED?st.position:(int)(st.progress * 100));
    ui_glow_popup_text(line, (ImVec4){1, 1, 1, 1});
    igProgressBar(st.stage == CLIP_UPLOAD_ENCODING ? st.progress * .5f : .5f + st.progress * .5f, (ImVec2){width, 0}, "");
    int pressed = ui_glow_popup_buttons(GLOW_KEY("TEXT_CANCEL_19766ED6"), 2, true, GLOW_KEY("TEXT_CLOSE_7D9EB7AC"));
    if (pressed == 1) clip_upload_cancel_for(upload_clip);
    if (pressed == 2) igCloseCurrentPopup();
  } else {
    if (mine && st.stage == CLIP_UPLOAD_FAILED) ui_glow_popup_text(st.error, (ImVec4){1, .45f, .45f, 1});
    if (!signed_in) ui_glow_popup_text(LocalizeText("TEXT_CLIP_UPLOAD_SIGN_IN"), (ImVec4){1, .72f, .3f, 1});
    else if (!verified) ui_glow_popup_text(LocalizeText("TEXT_CLIP_UPLOAD_VERIFY"), (ImVec4){1, .72f, .3f, 1});
    igTextUnformatted(LocalizeText("TEXT_CLIP_TITLE"), NULL);
    igSetNextItemWidth(width);
    igInputText("##upload_title", upload_title, sizeof(upload_title), 0, NULL, NULL);
    igTextUnformatted(LocalizeText("TEXT_CLIP_WHO"), NULL);
    const char* who[3] = {"TEXT_CLIP_PUBLIC", "TEXT_CLIP_UNLISTED", "TEXT_CLIP_PRIVATE"}, *hints[3] = {"TEXT_CLIP_PUBLIC_HINT", "TEXT_CLIP_UNLISTED_HINT", "TEXT_CLIP_PRIVATE_HINT"};
    for (int k = 0; k < 3; k++) {
      if (k) igSameLine(0, 16);
      if (igRadioButton_Bool(LocalizeText(who[k]), upload_visibility == k)) upload_visibility = k;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(hints[k]));
    }
    igTextDisabled("%s", LocalizeText(hints[upload_visibility]));
    char info[160];
    igCheckbox(LocalizeLabel("TEXT_CLIP_ANONYMOUS"), &upload_anonymous);
    igTextWrapped("%s", LocalizeText("TEXT_CLIP_ANONYMOUS_HINT"));
    snprintf(info, sizeof(info), LocalizeText("TEXT_CLIP_UPLOAD_INFO"), vip ? 60 : 30);
    igTextDisabled("%s", info);
    bool ready = signed_in && verified && !busy && upload_title[0];
    int pressed = ui_glow_popup_buttons(GLOW_KEY("TEXT_CLIP_UPLOAD_BUTTON"), 2, ready, GLOW_KEY("TEXT_CANCEL_19766ED6"));
    if (pressed == 1 && ready && !clip_upload_start(upload_clip, upload_title, upload_visibility, upload_score, vip, upload_anonymous)) ui_social_notify(LocalizeText("TEXT_CLIP_UPLOAD_BUSY"), true);
    if (pressed == 2) igCloseCurrentPopup();
    else if (!pressed) ui_dismiss_popup_outside();
  }
  igPopTextWrapPos();
  ui_glow_popup_end();
}
// My Clips, one folder open: its clips, each played by a click. A clip's title renames it when clicked; beside it
// a folder that shows the file in Explorer, and a bin that deletes it.
static bool rename_pending;
// A clip just saved from the editor (its name in the clips folder): its row flashes for a moment after the
// player is closed (flash_from: when it began).
static char flash_name[260];
static bool flash_pending;
static double flash_from = -100;
#define FLASH_SECONDS 2.4
#include "saved_library.inc"

// Settings: opens the Kill Cam window.
void killcam_settings_button(tenv* env, float width) {
  (void)env;
  if (igButton(LocalizeLabel("TEXT_KILLCAM_CONFIGURE"), (ImVec2){width, 0})) settings_open = true;
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_KILLCAM_BUTTON_HINT"));
}
// Main menu: My Clips. Always there; returns whether it was drawn.
bool killcam_menu_button(tenv* env, float width) {
  (void)env;
  // It wears the New bubble until a new player has clicked it once.
  // Later additions keep it on until each is found where it is (the comment ones in a clip's comments).
  bool later = !ui_settings_seen("TEXT_CLIP_BATTLEDOME_TAB")||!ui_settings_seen("TEXT_CLIP_ACK_ALL_NEW")||
      !ui_settings_seen("CLIP_COMMENT_REPLY")||!ui_settings_seen("CLIP_COMMENT_REACTIONS")||!ui_settings_seen("CLIP_COMMENT_TRANSLATE");
  bool unseen = !ui_settings_seen("KILLCAM_MY_CLIPS")||later;
  if (icon_button("##my_clips", ICON_FILM, 0xffffc878, LocalizeText("TEXT_KILLCAM_MY_CLIPS"), width)) {
    scan_saved();
    open_day = 0;
    saved_open = true;
    ui_settings_mark_seen("KILLCAM_MY_CLIPS");
    unseen = later;
  }
  if (unseen) {
    ImVec2 low, high;
    igGetItemRectMin(&low);
    igGetItemRectMax(&high);
    ui_settings_new_bubble_for(high.x - 34, low.y - igGetTextLineHeight()*.55f, high.y - low.y, "KILLCAM_MY_CLIPS");
  }
  return true;
}

#include "upload_queue_ui.inc"

void killcam_update(tenv* env) {
  tuser_data* usr = env->usr;
  user_settings* usrs = &usr->usrs;
  game_data* gdata = &usr->gdata;
  bool connected = gdata->curr_screen == PLAYING && gdata->conn == CONNECTED;
  recording_window=env->wnd->handle;
  capture_os_cursor=usrs->recording_capture_cursor;
  recording = usrs->kill_cam && connected && gpu_supported(env->ctx);
  keeps_out_laser = recording && !usrs->kill_cam_record_laser;
  keeps_out_crosshair = recording && !usrs->kill_cam_record_crosshair;
  int vip_state = ui_social_vip_state();
  if (vip_state >= 0) vip_member = vip_state == 1;
  if (vip_state >= 0) vip_level = vip_member ? ui_social_vip_level() : 0;
  capture_quality = usrs->kill_cam_quality >= 0 && usrs->kill_cam_quality < KILL_CAM_QUALITIES ? usrs->kill_cam_quality : KILL_CAM_MEDIUM;
  capture_rate = usrs->kill_cam_fps < 10 ? 10 : usrs->kill_cam_fps > refresh_rate() ? refresh_rate() : usrs->kill_cam_fps;
  // Without VIP: no Full quality, no more than 60 frames a second.
  if (!vip_member) {
    if (capture_quality >= KILL_CAM_FULL) capture_quality = KILL_CAM_HIGH;
  }
  if (vip_rate_cap() && capture_rate > vip_rate_cap()) capture_rate = vip_rate_cap();

  // The last answer the social service gave holds through an outage, and a
  // switch to another account replaces it.
  int state = ui_social_verified_state();
  if (state >= 0) account_verified = state == 1;
  if(connected)game_servers_want(env);
  clip_player_set_verified(account_verified);
  // Sound is taken while a game is recorded, and until the last clip of it is written: never in the menus.
  static bool clips_busy;
  int audio_target = usrs->kill_cam && usrs->kill_cam_audio > AUDIO_OFF && usrs->kill_cam_audio < AUDIO_TARGETS ? usrs->kill_cam_audio : AUDIO_OFF;
  audio_capture_set(recording || (clips_busy && audio_capture_rate()) ? audio_target : AUDIO_OFF);
  lock();
  if(connected){const char* address=gdata->result_server[0]?gdata->result_server:usrs->ipv4;const game_server_place* place=game_servers_find(address);shared.context.known=address[0]!=0;snprintf(shared.context.server,sizeof(shared.context.server),"%s",address);shared.context.battledome=place&&place->battledome;}
  shared.watermark = !account_verified;
  shared.keep = usrs->kill_cam_before + usrs->kill_cam_after + 2;
  if (shared.keep < save_that_length(usrs) + 1) shared.keep = save_that_length(usrs) + 1;
  shared.jpeg_quality = qualities[capture_quality].jpeg;
  // The game is over: close the clip in progress with what there is.
  if (was_recording && !recording) shared.flush = true;
  unlock();
  // A new game: its own count of recorded kills and of Save That.
  if (connected && !was_connected) {
    kills_this_game = saves_this_game = 0;
    kill_limit_told = false;
  }
  full_keys(env, connected);
  full_update(env);

  // Kills are counted by the game; a rise is a kill. Whom it was takes a
  // moment to learn (the victim's death arrives in a packet of its own), so
  // the kill is judged a quarter of a second later, or at once when the game ends.
  static struct { bool waiting; double clock, when; int kills; } judged;
  int kills = gdata->data.kills;
  if (!connected || !was_connected || kills < last_kills) last_kills = kills;
  // Each kill is a moment of the clips, whether or not it gets one of its own.
  if (recording && kills > last_kills) note_moment(CLIP_MOMENT_KILL);
  if (recording && kills > last_kills) {
    if (!judged.waiting) { judged.waiting = true; judged.clock = server_clock(); judged.when = seconds_now(); judged.kills = 0; }
    judged.kills += kills - last_kills;
  }
  last_kills = kills;
  if (judged.waiting && (!recording || server_clock() - judged.clock >= .25)) {
    judged.waiting = false;
    bool on_screen;
    char victim[CLIP_MOMENT_NAME];
    int score = victim_score(env, judged.clock, &on_screen, victim, sizeof(victim));
    // The victim's name on the kill's moment (the latest kill noted since the kill), for the clip's list of kills.
    if (victim[0]) {
      lock();
      for (unsigned k = shared.moment_total; k != (shared.moment_total > MOMENT_LOG ? shared.moment_total - MOMENT_LOG : 0); k--) {
        __typeof__(shared.moments[0])* m = &shared.moments[(k - 1) % MOMENT_LOG];
        if (m->time < judged.when - .2) break;
        if (m->kind == CLIP_MOMENT_KILL && !m->name[0]) { snprintf(m->name, sizeof(m->name), "%s", victim); break; }
      }
      unlock();
    }
    // Kept when the snake killed was on the screen and big enough. With Record
    // invalid Kills, also when it was out of sight or could not be told at all.
    if (usrs->kill_cam_invalid_kills ? score < 0 || score >= usrs->kill_cam_min_score : score >= usrs->kill_cam_min_score && on_screen) {
      // Only so many kills of one game are recorded, by the account (see kill_limit).
      int limit = kill_limit(), room = limit < 0 || judged.kills < limit - kills_this_game ? judged.kills : limit - kills_this_game;
      if (room > 0) {
        note_kill(usrs, score < 0 ? 0 : score, room, judged.when);
        kills_this_game += room;
      } else if (!kill_limit_told) {
        // Said once, at the first kill that is not recorded any more.
        kill_limit_told = true;
        show_notice(account_verified ? "TEXT_KILLCAM_LIMIT_VERIFIED" : "TEXT_KILLCAM_LIMIT_UNVERIFIED");
      }
    }
  }
  // The hotkey list marks Save That for a moment after each press.
  static double save_that_marked_until;
  if (recording && !ui_social_game_keyboard_captured() && hotkey_binding_pressed(env, usrs->save_that_hotkey.key)) {
    // For verified accounts, three times a game; as often as they like for VIP members.
    int limit = save_that_limit();
    if (!limit) show_notice("TEXT_SAVE_THAT_VERIFY");
    else if (limit > 0 && saves_this_game >= limit) show_notice("TEXT_SAVE_THAT_LIMIT");
    else {
      save_that(usrs);
      saves_this_game++;
      save_that_marked_until = seconds_now() + 1.5;
    }
  }
  usrs->save_that_hotkey.active = seconds_now() < save_that_marked_until;
  was_recording = recording;
  was_connected = connected;

  // Clips the worker has finished: announce each, and keep it at once when nothing is to be asked.
  bool keep_all = usrs->kill_cam_save_all || !usrs->kill_cam_popup, busy;
  lock();
  for (int i = 0; i < shared.clip_count; i++) {
    kill_clip* clip = &shared.clips[i];
    if (clip->announced) continue;
    clip->announced = true;
    toast.until = igGetTime() + 4;
    toast.has_thumb = clip->has_thumb;
    toast.manual = clip->kills == 0;
    toast.notice = NULL;
    memcpy(toast.thumb, clip->thumb, sizeof(toast.thumb));
    if (keep_all) save_clip(clip);
    else needs_review = true;
  }
  // Nothing to review in this mode: saved clips need no place in the list.
  if (keep_all && !clips_open) {
    int kept = 0;
    for (int i = 0; i < shared.clip_count; i++)
      if (!shared.clips[i].saved && !shared.clips[i].removed) shared.clips[kept++] = shared.clips[i];
    shared.clip_count = kept;
  }
  busy = shared.pending.active || shared.flush || shared.writing || shared.raw_count;
  unlock();
  clips_busy = busy;

  if (needs_review && gdata->conn == DISCONNECTED && !busy) {
    needs_review = false;
    if (usrs->kill_cam_popup && !usrs->kill_cam_save_all) {
      clips_open = true;
      igSetNextWindowFocus();
    }
  }

  ImFont* font = usr->imgui_data.regular_font[usrs->ui_font_size];
  if (font) igPushFont(font, font->LegacySize);
  // Not over a running game: the windows belong to the menus, and so does the player.
  if (gdata->conn != DISCONNECTED || (!saved_open && !clips_open)){clip_player_music_library_stop();clip_player_close();}
  if (gdata->conn == DISCONNECTED) {
    draw_settings(env);
    draw_saved(env);
    draw_clips(env);
  }
  draw_toast(connected && usrs->hide_ui_hotkey.active);
  draw_full(env, connected, usrs->hide_ui_hotkey.active && !full.menu);
  draw_upload_queue(env);
  if (font) igPopFont();
}

void killcam_init(tenv* env) {
  make_folder("app/res/user");
  rename("clips", CLIP_FOLDER);
  make_folder(CLIP_FOLDER);
  make_folder(SESSION_FOLDER);
  // Clips of the last run that were never saved.
  remove_session_leftovers();
  lock_init();
  memset(&shared, 0, sizeof(shared));
  shared.keep = 11;
  shared.jpeg_quality = 70;
  memset(&full, 0, sizeof(full));
#ifdef _WIN32
  worker_handle = CreateThread(NULL, 0, worker_main, NULL, 0, NULL);
  worker_started = worker_handle != NULL;
  // Compressing must never take time from the game.
  if (worker_started) SetThreadPriority(worker_handle, THREAD_PRIORITY_BELOW_NORMAL);
#else
  worker_started = pthread_create(&worker_handle, NULL, worker_main, NULL) == 0;
#endif
  // Helpers for the worker, so Full quality keeps up; the frames in flight follow how many compress at once.
  int wanted = worker_started ? processor_count() - 2 : 0;
  if (wanted > ENCODERS_MAX) wanted = ENCODERS_MAX;
  encoders_quit = false;
  for (encoder_count = 0; encoder_count < wanted; encoder_count++) {
#ifdef _WIN32
    encoder_handles[encoder_count] = CreateThread(NULL, 0, encoder_main, NULL, 0, NULL);
    if (!encoder_handles[encoder_count]) break;
    SetThreadPriority(encoder_handles[encoder_count], THREAD_PRIORITY_BELOW_NORMAL);
#else
    if (pthread_create(&encoder_handles[encoder_count], NULL, encoder_main, NULL)) break;
#endif
  }
  raw_limit = encoder_count + 3 < RAW_QUEUE ? encoder_count + 3 : RAW_QUEUE;
  if (worker_started) {
    env->ctx->after_render_user = NULL;
    env->ctx->after_render = capture_frame;
  }
}

void killcam_destroy(tenv* env) {
 clip_player_music_library_stop();free(library_seen);library_seen=NULL;library_seen_count=library_seen_capacity=0;library_seen_loaded=false;
  env->ctx->after_render = NULL;
  recording = false;
  // A full recording still running is finished by the worker as it leaves.
  full_stop(NULL);
  if (worker_started) {
    lock();
    shared.quit = true;
    unlock();
#ifdef _WIN32
    WaitForSingleObject(worker_handle, 5000);
    CloseHandle(worker_handle);
#else
    pthread_join(worker_handle, NULL);
#endif
    worker_started = false;
  }
  lock();
  encoders_quit = true;
  unlock();
  for (int i = 0; i < encoder_count; i++) {
#ifdef _WIN32
    WaitForSingleObject(encoder_handles[i], 5000);
    CloseHandle(encoder_handles[i]);
#else
    pthread_join(encoder_handles[i], NULL);
#endif
  }
  encoder_count = 0;
  for (int i = 0; i < shared.raw_count; i++) { free(shared.raw[i].pixels); free(shared.raw[i].jpeg); }
  shared.raw_count = 0;
  for (int i = 0; i < SPARE_BUFFERS; i++) { free(spare[i].data); spare[i].data = NULL; }
  // Unsaved clips do not outlive the game.
  for (int i = 0; i < shared.clip_count; i++)
    if (!shared.clips[i].saved) delete_clip(&shared.clips[i]);
  gpu_release(env->ctx);
  audio_capture_shutdown();
  music_audio_shutdown();
}

const char* killcam_recording_nick(const tenv* env) {
  const user_settings* s = &env->usr->usrs;
  return recording && vip_member && s->recording_custom_nick ? (s->recording_nick[0] ? s->recording_nick : "Player") : recording?s->nickname:NULL;
}
const char* killcam_recording_skin(const tenv* env) {
  const user_settings* s=&((const tuser_data*)env->usr)->usrs;
  return recording&&vip_member&&s->recording_custom_skin&&s->recording_skin_code[0]?s->recording_skin_code:NULL;
}
