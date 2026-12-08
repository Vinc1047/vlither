#include "animated_background.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <external/stb/stb_image.h>
#include <external/stb/stb_gif_frames.h>

#ifdef _WIN32
#define COBJMACROS
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#endif

#define LONGEST 1280             // a frame's longer side at most
#define GIF_FILE_MAX (100 << 20) // a GIF's file at most
#define GIF_FRAMES_MAX 20000     // and its frames
#define GIF_BUDGET (192u << 20)  // a GIF's frames at most, decoded

struct animated_background {
  int w, h;  // the frames' size, the texture's
  texture* tex;
  VkBuffer staging;
  VmaAllocation staging_memory;
  void* staging_data;
  VkCommandBuffer upload_cmd;
  VkFence upload_fence;
  bool pending, handed_out;
  bool uploaded;   // the texture has had a frame: it is laid out for reading
  double started;  // when the first frame was shown, on now_seconds()
  // A GIF: every frame, and when each ends (milliseconds from the start), and the one shown.
  uint8_t* frames;
  int frame_count, *ends, total, shown;
#ifdef _WIN32
  // An MP4: a thread decodes it, keeping time, and hands over each frame as it is due.
  bool video, video_failed;
  volatile LONG video_refs;
  CRITICAL_SECTION lock;
  volatile LONG stop;
  uint8_t* latest;
  volatile LONG latest_seq;
  LONG shown_seq;
  wchar_t path[512];
#endif
};

static double now_seconds(void) {
#ifdef _WIN32
  LARGE_INTEGER count, rate;
  QueryPerformanceCounter(&count);
  QueryPerformanceFrequency(&rate);
  return (double)count.QuadPart / rate.QuadPart;
#else
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
#endif
}

bool animated_background_file(const char* path) {
  unsigned char head[12] = {0};
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  size_t got = fread(head, 1, sizeof(head), f);
  fclose(f);
  if (got >= 6 && !memcmp(head, "GIF8", 4)) return true;
  // An MP4 (or MOV) starts with a box of type "ftyp".
  return got >= 8 && !memcmp(head + 4, "ftyp", 4);
}

// The size a frame of w x h is shown at: its longer side LONGEST at most.
static void fitted(int w, int h, int* tw, int* th) {
  float scale = fminf(1, (float)LONGEST / (w > h ? w : h));
  *tw = (int)fmaxf(1, roundf(w * scale));
  *th = (int)fmaxf(1, roundf(h * scale));
}
// RGBA pixels of w x h made tw x th (each the nearest of the picture's).
static void shrink(const uint8_t* from, int w, int h, uint8_t* to, int tw, int th) {
  for (int y = 0; y < th; y++) {
    const uint8_t* row = from + (size_t)(y * h / th) * w * 4;
    for (int x = 0; x < tw; x++) memcpy(to + ((size_t)y * tw + x) * 4, row + (size_t)(x * w / tw) * 4, 4);
  }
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
// Its texture (one level, no mipmaps: it changes every frame) and the buffer frames go to it through.
static bool make_texture(tcontext* ctx, animated_background* a) {
  if (vkAllocateCommandBuffers(ctx->device, &(VkCommandBufferAllocateInfo){
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = ctx->cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1}, &a->upload_cmd) != VK_SUCCESS)
    return false;
  if (vkCreateFence(ctx->device, &(VkFenceCreateInfo){.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO},
                    NULL, &a->upload_fence) != VK_SUCCESS) return false;
  texture* t = calloc(1, sizeof(texture));
  if (!t) return false;
  if (vmaCreateImage(ctx->allocator,
                     &(VkImageCreateInfo){.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                          .imageType = VK_IMAGE_TYPE_2D,
                                          .format = VK_FORMAT_R8G8B8A8_UNORM,
                                          .extent = {(uint32_t)a->w, (uint32_t)a->h, 1},
                                          .mipLevels = 1,
                                          .arrayLayers = 1,
                                          .samples = VK_SAMPLE_COUNT_1_BIT,
                                          .tiling = VK_IMAGE_TILING_OPTIMAL,
                                          .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                          .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
                                          .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED},
                     &(VmaAllocationCreateInfo){.usage = VMA_MEMORY_USAGE_AUTO}, &t->image, &t->memory, NULL) != VK_SUCCESS) {
    free(t);
    return false;
  }
  if (vkCreateImageView(ctx->device,
                        &(VkImageViewCreateInfo){.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                                                 .image = t->image,
                                                 .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                                 .format = VK_FORMAT_R8G8B8A8_UNORM,
                                                 .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}},
                        NULL, &t->view) != VK_SUCCESS) {
    vmaDestroyImage(ctx->allocator, t->image, t->memory);
    free(t);
    return false;
  }
  VmaAllocationInfo info;
  if (vmaCreateBuffer(ctx->allocator,
                      &(VkBufferCreateInfo){.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                                            .size = (VkDeviceSize)a->w * a->h * 4,
                                            .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                            .sharingMode = VK_SHARING_MODE_EXCLUSIVE},
                      &(VmaAllocationCreateInfo){.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
                                                 .usage = VMA_MEMORY_USAGE_AUTO},
                      &a->staging, &a->staging_memory, &info) != VK_SUCCESS) {
    destroy_texture(ctx, t);
    return false;
  }
  a->staging_data = info.pMappedData;
  t->size[0] = a->w;
  t->size[1] = a->h;
  a->tex = t;
  return true;
}
// All draws and uploads use the graphics queue. Leave the last frame on screen
// while the staging buffer is still in use.
static bool upload(tcontext* ctx, animated_background* a, const uint8_t* pixels) {
  if (a->pending) {
    if (vkGetFenceStatus(ctx->device, a->upload_fence) != VK_SUCCESS) return false;
    a->pending = false;
    if (vkResetFences(ctx->device, 1, &a->upload_fence) != VK_SUCCESS) return false;
  }
  memcpy(a->staging_data, pixels, (size_t)a->w * a->h * 4);
  vmaFlushAllocation(ctx->allocator, a->staging_memory, 0, VK_WHOLE_SIZE);
  VkCommandBuffer cmd = a->upload_cmd;
  if (vkResetCommandBuffer(cmd, 0) != VK_SUCCESS ||
      vkBeginCommandBuffer(cmd, &(VkCommandBufferBeginInfo){.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
          .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT}) != VK_SUCCESS) return false;
  barrier(cmd, a->tex->image, a->uploaded ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          a->uploaded ? VK_ACCESS_SHADER_READ_BIT : 0, VK_ACCESS_TRANSFER_WRITE_BIT,
          a->uploaded ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  vkCmdCopyBufferToImage(cmd, a->staging, a->tex->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                         &(VkBufferImageCopy){.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                              .imageExtent = {(uint32_t)a->w, (uint32_t)a->h, 1}});
  barrier(cmd, a->tex->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  if (vkEndCommandBuffer(cmd) != VK_SUCCESS ||
      vkQueueSubmit(ctx->queue, 1, &(VkSubmitInfo){.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
          .commandBufferCount = 1, .pCommandBuffers = &cmd}, a->upload_fence) != VK_SUCCESS) return false;
  a->pending = a->uploaded = true;
  return true;
}

// A GIF: its frames read one at a time (stbi_gif_next puts each together over the ones before), each made smaller
// as it comes. When they would pass the budget, the ones kept so far are made smaller again, and so are the rest.
static bool gif_load(animated_background* a, const char* path) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  rewind(f);
  if (size <= 0 || size > GIF_FILE_MAX) { fclose(f); return false; }
  unsigned char* bytes = malloc((size_t)size);
  bool read = bytes && fread(bytes, 1, (size_t)size, f) == (size_t)size;
  fclose(f);
  int w = 0, h = 0, c = 0;
  // Larger than 4096 on a side is far more than a background shows.
  if (!read || !stbi_info_from_memory(bytes, (int)size, &w, &h, &c) || w < 1 || h < 1 || w > 4096 || h > 4096) { free(bytes); return false; }
  stbi_gif_reader* reader = stbi_gif_open(bytes, (int)size);
  if (!reader) { free(bytes); return false; }
  int tw, th, count = 0, room = 0, at = 0, fw, fh, delay;
  fitted(w, h, &tw, &th);
  bool ok = true;
  const unsigned char* frame;
  while (ok && count < GIF_FRAMES_MAX && (frame = stbi_gif_next(reader, &fw, &fh, &delay))) {
    if (fw != w || fh != h) { ok = false; break; }
    while ((size_t)tw * th * 4 * (count + 1) > GIF_BUDGET && tw > 16 && th > 16) {
      int sw = tw * 4 / 5, sh = th * 4 / 5;
      for (int i = 0; i < count; i++) shrink(a->frames + (size_t)i * tw * th * 4, tw, th, a->frames + (size_t)i * sw * sh * 4, sw, sh);
      tw = sw;
      th = sh;
    }
    if (count == room) {
      room = room ? room * 2 : 16;
      uint8_t* frames = realloc(a->frames, (size_t)tw * th * 4 * room);
      int* ends = realloc(a->ends, sizeof(int) * room);
      if (frames) a->frames = frames;
      if (ends) a->ends = ends;
      if (!frames || !ends) { ok = false; break; }
    }
    shrink(frame, w, h, a->frames + (size_t)count * tw * th * 4, tw, th);
    // As browsers do: a frame of no time, or almost none, stays a tenth of a second.
    at += delay < 20 ? 100 : delay;
    a->ends[count++] = at;
  }
  stbi_gif_close(reader);
  free(bytes);
  if (!ok || count < 1) return false;
  a->w = tw;
  a->h = th;
  a->frame_count = count;
  a->total = at;
  return true;
}

#ifdef _WIN32
// Media Foundation, loaded when first needed (as clip_export.c does); its identifiers under names of our own.
static const GUID major_type = {0x48eba18e, 0xf8c9, 0x4687, {0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f}};
static const GUID sub_type = {0xf7e34c9a, 0x42e8, 0x4714, {0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5}};
static const GUID video_type = {0x73646976, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID rgb32 = {0x00000016, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID frame_size = {0x1652c33d, 0xd6b2, 0x4012, {0xb8, 0x34, 0x72, 0x03, 0x08, 0x49, 0xa3, 0x7d}};
static const GUID default_stride = {0x644b4e48, 0x1e02, 0x4516, {0xb0, 0xeb, 0xc0, 0x1c, 0xa9, 0xd4, 0x9a, 0xc6}};
static const GUID video_processing = {0xfb394f3d, 0xccf1, 0x42ee, {0xbb, 0xb3, 0xf9, 0xb8, 0x45, 0xd5, 0x68, 0x1d}};
static const GUID content_type = {0xfc358289, 0x3cb6, 0x460c, {0xa4, 0x24, 0xb6, 0x68, 0x12, 0x60, 0x37, 0x5a}};
static const IID attributes_iid = {0x2cd2d921, 0xc447, 0x44a7, {0xa1, 0x3c, 0x4a, 0xda, 0xbf, 0xc2, 0x47, 0xe3}};
static const GUID no_format = {0};
static struct {
  bool tried, ok;
  HRESULT(WINAPI* startup)(ULONG, DWORD);
  HRESULT(WINAPI* shutdown)(void);
  HRESULT(WINAPI* attributes)(IMFAttributes**, UINT32);
  HRESULT(WINAPI* media_type)(IMFMediaType**);
  HRESULT(WINAPI* file)(MF_FILE_ACCESSMODE, MF_FILE_OPENMODE, MF_FILE_FLAGS, LPCWSTR, IMFByteStream**);
  HRESULT(WINAPI* reader)(IMFByteStream*, IMFAttributes*, IMFSourceReader**);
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
  mf.file = (void*)GetProcAddress(platform, "MFCreateFile");
  mf.reader = (void*)GetProcAddress(readwrite, "MFCreateSourceReaderFromByteStream");
  mf.ok = mf.startup && mf.shutdown && mf.attributes && mf.media_type && mf.file && mf.reader;
  return mf.ok;
}
// The video's reader, its picture as B, G, R, x: NULL when Windows cannot read the file. The file is read as an
// MP4 whatever its name (the background's file ends in .image).
static IMFSourceReader* mp4_reader(const wchar_t* path, int* w, int* h, LONG* stride) {
  IMFByteStream* stream = NULL;
  IMFAttributes *stream_attributes = NULL, *attributes = NULL;
  IMFSourceReader* reader = NULL;
  IMFMediaType *wanted = NULL, *given = NULL;
  bool ok = SUCCEEDED(mf.file(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE, path, &stream));
  if (ok && SUCCEEDED(IMFByteStream_QueryInterface(stream, &attributes_iid, (void**)&stream_attributes)))
    IMFAttributes_SetString(stream_attributes, &content_type, L"video/mp4");
  ok = ok && SUCCEEDED(mf.attributes(&attributes, 1));
  if (ok) IMFAttributes_SetUINT32(attributes, &video_processing, TRUE);
  ok = ok && SUCCEEDED(mf.reader(stream, attributes, &reader));
  if (ok) {
    IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
  }
  ok = ok && SUCCEEDED(mf.media_type(&wanted));
  if (ok) {
    IMFMediaType_SetGUID(wanted, &major_type, &video_type);
    IMFMediaType_SetGUID(wanted, &sub_type, &rgb32);
  }
  ok = ok && SUCCEEDED(IMFSourceReader_SetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, wanted));
  ok = ok && SUCCEEDED(IMFSourceReader_GetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &given));
  UINT64 size = 0;
  ok = ok && SUCCEEDED(IMFMediaType_GetUINT64(given, &frame_size, &size));
  if (ok) {
    *w = (int)(size >> 32);
    *h = (int)(size & 0xffffffff);
    UINT32 raw = 0;
    *stride = SUCCEEDED(IMFMediaType_GetUINT32(given, &default_stride, &raw)) ? (LONG)(INT32)raw : *w * 4;
    ok = *w > 0 && *h > 0 && *w <= 8192 && *h <= 8192;
  }
  if (given) IMFMediaType_Release(given);
  if (wanted) IMFMediaType_Release(wanted);
  if (attributes) IMFAttributes_Release(attributes);
  if (stream_attributes) IMFAttributes_Release(stream_attributes);
  if (stream) IMFByteStream_Release(stream);
  if (!ok && reader) { IMFSourceReader_Release(reader); reader = NULL; }
  return reader;
}
static void release_video(animated_background* a) {
  if (InterlockedDecrement(&a->video_refs)) return;
  DeleteCriticalSection(&a->lock);
  free(a->latest);
  free(a);
}

// The decoding thread: frames read in turn, each handed over when its time comes; at the end, from the start again.
static DWORD WINAPI mp4_thread(void* argument) {
  animated_background* a = argument;
  bool com = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED)), started = SUCCEEDED(mf.startup(MF_VERSION, MFSTARTUP_LITE));
  int w = 0, h = 0;
  LONG stride = 0;
  IMFSourceReader* reader = started ? mp4_reader(a->path, &w, &h, &stride) : NULL;
  uint8_t* frame = NULL;
  if (reader) {
    fitted(w, h, &a->w, &a->h);
    a->latest = malloc((size_t)a->w * a->h * 4);
    frame = malloc((size_t)a->w * a->h * 4);
  }
  bool first = true;
  double clock_start = 0;
  LONGLONG loop_base = 0, last = 0;  // 100 ns units: where this round started, and the last frame's time
  while (reader && a->latest && frame && !InterlockedCompareExchange(&a->stop, 0, 0)) {
    DWORD index = 0, flags = 0;
    LONGLONG at = 0;
    IMFSample* sample = NULL;
    if (FAILED(IMFSourceReader_ReadSample(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &index, &flags, &at, &sample))) break;
    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
      if (sample) IMFSample_Release(sample);
      if (first) break;  // nothing in it
      PROPVARIANT start;
      PropVariantInit(&start);
      start.vt = VT_I8;
      start.hVal.QuadPart = 0;
      if (FAILED(IMFSourceReader_SetCurrentPosition(reader, &no_format, &start))) break;
      loop_base += last + 333333;  // the last frame's own time, about a thirtieth of a second
      last = 0;
      continue;
    }
    if (!sample) continue;
    IMFMediaBuffer* buffer = NULL;
    bool decoded = false;
    BYTE* data = NULL;
    DWORD length = 0;
    if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(sample, &buffer)) && SUCCEEDED(IMFMediaBuffer_Lock(buffer, &data, NULL, &length))) {
      LONG pitch = stride < 0 ? -stride : stride;
      if (pitch >= w * 4 && (uint64_t)pitch * h <= length) {
        decoded = true;
        // B, G, R, x rows (from the bottom when the stride is negative) as R, G, B, A, made smaller.
        for (int y = 0; y < a->h; y++) {
          int source_y = y * h / a->h;
          const BYTE* row = data + (size_t)(stride < 0 ? h - 1 - source_y : source_y) * pitch;
          uint8_t* out = frame + (size_t)y * a->w * 4;
          for (int x = 0; x < a->w; x++) {
            const BYTE* p = row + (size_t)(x * w / a->w) * 4;
            out[x * 4] = p[2];
            out[x * 4 + 1] = p[1];
            out[x * 4 + 2] = p[0];
            out[x * 4 + 3] = 255;
          }
        }
      }
      IMFMediaBuffer_Unlock(buffer);
    }
    if (buffer) IMFMediaBuffer_Release(buffer);
    IMFSample_Release(sample);
    if (!decoded) continue;
    last = at;
    LONGLONG when = loop_base + at;
    if (first) {
      first = false;
      clock_start = now_seconds() - when / 1e7;
    } else {
      // Its time: waited for in small steps, so a stop is never long in coming.
      for (double due = clock_start + when / 1e7; !InterlockedCompareExchange(&a->stop, 0, 0) && now_seconds() < due;) {
        double left = due - now_seconds();
        Sleep(left > .02 ? 20 : (DWORD)(left * 1000) + 1);
      }
    }
    EnterCriticalSection(&a->lock);
    memcpy(a->latest, frame, (size_t)a->w * a->h * 4);
    InterlockedIncrement(&a->latest_seq);
    LeaveCriticalSection(&a->lock);
  }
  free(frame);
  if (reader) IMFSourceReader_Release(reader);
  if (started) mf.shutdown();
  if (com) CoUninitialize();
  release_video(a);
  return 0;
}
#endif

animated_background* animated_background_open(tcontext* ctx, const char* path, texture** tex) {
  *tex = NULL;
  animated_background* a = calloc(1, sizeof(animated_background));
  if (!a) return NULL;
  a->shown = -1;
  unsigned char head[4] = {0};
  FILE* f = fopen(path, "rb");
  if (f) { if (fread(head, 1, 4, f) != 4) head[0] = 0; fclose(f); }
  if (!memcmp(head, "GIF8", 4)) {
    if (!gif_load(a, path) || !make_texture(ctx, a) || !upload(ctx, a, a->frames)) {
      animated_background_close(ctx, a);
      return NULL;
    }
    a->shown = 0;
  }
#ifdef _WIN32
  else {
    if (!mf_load() || !MultiByteToWideChar(CP_UTF8, 0, path, -1, a->path, 512)) { free(a); return NULL; }
    a->video = true;
    a->video_refs = 2;
    InitializeCriticalSection(&a->lock);
    HANDLE thread = CreateThread(NULL, 0, mp4_thread, a, 0, NULL);
    if (!thread) { release_video(a); animated_background_close(ctx, a); return NULL; }
    CloseHandle(thread);
  }
#else
  else { free(a); return NULL; }
#endif
  a->started = now_seconds();
  *tex = a->tex;
  a->handed_out = *tex != NULL;
  return a;
}

animated_background* animated_texture_create(tcontext* ctx, int w, int h, texture** tex) {
  *tex = NULL;
  if (w < 1 || h < 1 || w > 8192 || h > 8192) return NULL;
  animated_background* a = calloc(1, sizeof(animated_background));
  if (!a) return NULL;
  a->w = w, a->h = h, a->shown = -1;
  uint8_t* black = calloc((size_t)w * h, 4);
  if (!black || !make_texture(ctx, a)) { free(black); animated_background_close(ctx, a); return NULL; }
  for (size_t i = 3; i < (size_t)w * h * 4; i += 4) black[i] = 255;
  bool queued = upload(ctx, a, black);
  free(black);
  if (!queued) { animated_background_close(ctx, a); return NULL; }
  *tex = a->tex;
  a->handed_out = true;
  return a;
}
bool animated_texture_upload(tcontext* ctx, animated_background* a, const uint8_t* rgba) {
  return a && a->tex && rgba && upload(ctx, a, rgba);
}
texture* animated_background_update(tcontext* ctx, animated_background* a) {
  if (!a) return NULL;
#ifdef _WIN32
  if (a->video) {
    LONG seq = InterlockedCompareExchange(&a->latest_seq, 0, 0);
    if (seq != a->shown_seq && !a->video_failed) {
      if (!a->tex && !make_texture(ctx, a)) a->video_failed = true;
      if (!a->video_failed && TryEnterCriticalSection(&a->lock)) {
        if (upload(ctx, a, a->latest)) a->shown_seq = a->latest_seq;
        LeaveCriticalSection(&a->lock);
      }
    }
    if (a->uploaded) a->handed_out = true;
    return a->handed_out ? a->tex : NULL;
  }
#endif
  if (a->frame_count < 2 || a->total <= 0) return a->tex;
  int at = (int)fmod((now_seconds() - a->started) * 1000, a->total), frame = 0;
  while (frame < a->frame_count - 1 && a->ends[frame] <= at) frame++;
  if (frame != a->shown && upload(ctx, a, a->frames + (size_t)frame * a->w * a->h * 4))
    a->shown = frame;
  return a->tex;
}

void animated_background_close(tcontext* ctx, animated_background* a) {
  if (!a) return;
#ifdef _WIN32
  if (a->video) InterlockedExchange(&a->stop, 1);
#endif
  if (a->pending) vkWaitForFences(ctx->device, 1, &a->upload_fence, VK_TRUE, UINT64_MAX);
  if (a->upload_cmd) vkFreeCommandBuffers(ctx->device, ctx->cmd_pool, 1, &a->upload_cmd);
  if (a->upload_fence) vkDestroyFence(ctx->device, a->upload_fence, NULL);
  if (a->staging) vmaDestroyBuffer(ctx->allocator, a->staging, a->staging_memory);
  if (a->tex && !a->handed_out) destroy_texture(ctx, a->tex);
#ifdef _WIN32
  if (a->video) { release_video(a); return; }
#endif
  free(a->frames);
  free(a->ends);
  free(a);
}
