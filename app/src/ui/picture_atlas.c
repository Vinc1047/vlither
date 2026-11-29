#include "picture_atlas.h"

#include <stdlib.h>
#include <string.h>

#define ATLAS_SIZE 4096
#define SLOT 64
#define GRID (ATLAS_SIZE / SLOT)
#define MAX_PICTURES 1024
#define MAX_PENDING 64
#define MAX_SIDE 1920

// A picture's place in the atlas: cols x rows slots from (x, y).
typedef struct picture {
  uint64_t hash;
  int w, h, frame;
  uint8_t x, y, cols, rows;
  bool used, ready;
} picture;

static picture pictures[MAX_PICTURES];
static uint16_t grid[GRID][GRID];  // picture index + 1, or 0 when free
static struct { int picture; uint32_t* pixels; } pending[MAX_PENDING];
static int pending_count;
static VkImage image;
static VkImageView view;
static VmaAllocation memory;
static VkDescriptorSet atlas_set;
static bool failed;  // the atlas could not be created: everything is drawn the old way

// Pictures are told apart by their contents, so one that changes gets a new place.
static uint64_t picture_hash(const uint32_t* pixels, int w, int h) {
  uint64_t hash = 1469598103934665603ull ^ ((uint64_t)w << 32 | (uint32_t)h);
  for (int i = 0, count = w * h; i < count; i++) hash = (hash ^ pixels[i]) * 1099511628211ull;
  return hash ? hash : 1;
}

static void release(int index) {
  picture* p = &pictures[index];
  for (int y = p->y; y < p->y + p->rows; y++)
    for (int x = p->x; x < p->x + p->cols; x++) grid[y][x] = 0;
  p->used = p->ready = false;
}

static bool place(int index, int cols, int rows) {
  for (int y = 0; y + rows <= GRID; y++)
    for (int x = 0; x + cols <= GRID; x++) {
      bool is_free = true;
      for (int j = y; j < y + rows && is_free; j++)
        for (int i = x; i < x + cols; i++)
          if (grid[j][i]) { is_free = false; break; }
      if (!is_free) continue;
      for (int j = y; j < y + rows; j++)
        for (int i = x; i < x + cols; i++) grid[j][i] = (uint16_t)(index + 1);
      pictures[index].x = (uint8_t)x;
      pictures[index].y = (uint8_t)y;
      pictures[index].cols = (uint8_t)cols;
      pictures[index].rows = (uint8_t)rows;
      return true;
    }
  return false;
}

// Queues a new picture. Makes room by dropping the ones longest unseen, never one drawn this frame or the last.
static void add(const uint32_t* pixels, int w, int h, uint64_t hash, int frame) {
  if (pending_count == MAX_PENDING) return;
  int cols = (w + SLOT - 1) / SLOT, rows = (h + SLOT - 1) / SLOT, index = -1;
  for (int i = 0; i < MAX_PICTURES; i++)
    if (!pictures[i].used) { index = i; break; }
  bool placed = false;
  for (int attempt = 0; attempt < MAX_PICTURES && !placed; attempt++) {
    if (index >= 0 && place(index, cols, rows)) { placed = true; break; }
    int oldest = -1;
    for (int i = 0; i < MAX_PICTURES; i++)
      if (pictures[i].used && pictures[i].ready && pictures[i].frame < frame - 1 && (oldest < 0 || pictures[i].frame < pictures[oldest].frame)) oldest = i;
    if (oldest < 0) return;
    release(oldest);
    if (index < 0) index = oldest;
  }
  if (!placed) return;
  uint32_t* copy = malloc((size_t)w * h * 4);
  if (!copy) { release(index); return; }
  memcpy(copy, pixels, (size_t)w * h * 4);
  pictures[index].hash = hash;
  pictures[index].w = w;
  pictures[index].h = h;
  pictures[index].frame = frame;
  pictures[index].used = true;
  pictures[index].ready = false;
  pending[pending_count].picture = index;
  pending[pending_count++].pixels = copy;
}

bool picture_atlas_draw_cached(ImDrawList* draw, const uint32_t* pixels, int w, int h, ImVec2 min, ImVec2 max, float rounding, uint64_t* cached_hash) {
  if (failed || !pixels || w < 1 || h < 1 || w > MAX_SIDE || h > MAX_SIDE) return false;
  uint64_t hash = cached_hash&&*cached_hash?*cached_hash:picture_hash(pixels,w,h);
  if(cached_hash)*cached_hash=hash;
  int frame = igGetFrameCount();
  for (int i = 0; i < MAX_PICTURES; i++) {
    picture* p = &pictures[i];
    if (!p->used || p->hash != hash || p->w != w || p->h != h) continue;
    p->frame = frame;
    if (!p->ready || !atlas_set) return false;
    // Half a texel in from the edges, so a neighbour's pixels never bleed in.
    ImVec2 uv0 = {(p->x * SLOT + .5f) / ATLAS_SIZE, (p->y * SLOT + .5f) / ATLAS_SIZE};
    ImVec2 uv1 = {(p->x * SLOT + w - .5f) / ATLAS_SIZE, (p->y * SLOT + h - .5f) / ATLAS_SIZE};
    ImTextureRef ref = {._TexID = (ImTextureID)(uintptr_t)atlas_set};
    if (rounding > 0) ImDrawList_AddImageRounded(draw, ref, min, max, uv0, uv1, 0xffffffff, rounding, 0);
    else ImDrawList_AddImage(draw, ref, min, max, uv0, uv1, 0xffffffff);
    return true;
  }
  add(pixels, w, h, hash, frame);
  return false;
}

bool picture_atlas_draw(ImDrawList* draw,const uint32_t* pixels,int w,int h,ImVec2 min,ImVec2 max,float rounding){return picture_atlas_draw_cached(draw,pixels,w,h,min,max,rounding,NULL);}

bool picture_atlas_draw_quad(ImDrawList* draw, const uint32_t* pixels, int w, int h, ImVec2 top_left, ImVec2 top_right, ImVec2 bottom_right, ImVec2 bottom_left, ImU32 color) {
  if (failed || !pixels || w < 1 || h < 1 || w > MAX_SIDE || h > MAX_SIDE) return false;
  uint64_t hash = picture_hash(pixels, w, h);
  int frame = igGetFrameCount();
  for (int i = 0; i < MAX_PICTURES; i++) {
    picture* p = &pictures[i];
    if (!p->used || p->hash != hash || p->w != w || p->h != h) continue;
    p->frame = frame;
    if (!p->ready || !atlas_set) return false;
    float u0 = (p->x * SLOT + .5f) / ATLAS_SIZE, v0 = (p->y * SLOT + .5f) / ATLAS_SIZE;
    float u1 = (p->x * SLOT + w - .5f) / ATLAS_SIZE, v1 = (p->y * SLOT + h - .5f) / ATLAS_SIZE;
    ImDrawList_AddImageQuad(draw, (ImTextureRef){._TexID = (ImTextureID)(uintptr_t)atlas_set}, top_left, top_right, bottom_right, bottom_left,
                            (ImVec2){u0, v0}, (ImVec2){u1, v0}, (ImVec2){u1, v1}, (ImVec2){u0, v1}, color);
    return true;
  }
  add(pixels, w, h, hash, frame);
  return false;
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

static bool create(tenv* env) {
  tcontext* ctx = env->ctx;
  if (vmaCreateImage(ctx->allocator,
                     &(VkImageCreateInfo){.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                          .imageType = VK_IMAGE_TYPE_2D,
                                          .format = VK_FORMAT_R8G8B8A8_UNORM,
                                          .extent = {ATLAS_SIZE, ATLAS_SIZE, 1},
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
  return true;
}

void picture_atlas_flush(tenv* env) {
  if (!pending_count || failed) return;
  tcontext* ctx = env->ctx;
  bool fresh = image == VK_NULL_HANDLE;
  if (fresh && (!env->usr->r || !create(env))) {
    // No atlas: drop what was queued and let everything be drawn the old way.
    failed = env->usr->r != NULL;
    if (failed) {
      for (int i = 0; i < pending_count; i++) { release(pending[i].picture); free(pending[i].pixels); }
      pending_count = 0;
    }
    return;
  }
  size_t bytes = 0;
  for (int i = 0; i < pending_count; i++) bytes += (size_t)pictures[pending[i].picture].w * pictures[pending[i].picture].h * 4;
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
    return;  // tried again next frame

  vkResetCommandBuffer(ctx->transfer_cmd, 0);
  vkBeginCommandBuffer(ctx->transfer_cmd, &(VkCommandBufferBeginInfo){.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO});
  // Frames already submitted read the atlas before this runs: the queue keeps the order.
  barrier(ctx->transfer_cmd, fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          fresh ? 0 : VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
          fresh ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  size_t offset = 0;
  for (int i = 0; i < pending_count; i++) {
    const picture* p = &pictures[pending[i].picture];
    size_t size = (size_t)p->w * p->h * 4;
    memcpy((uint8_t*)staging_info.pMappedData + offset, pending[i].pixels, size);
    vkCmdCopyBufferToImage(ctx->transfer_cmd, staging, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                           &(VkBufferImageCopy){.bufferOffset = offset,
                                                .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                                .imageOffset = {p->x * SLOT, p->y * SLOT, 0},
                                                .imageExtent = {(uint32_t)p->w, (uint32_t)p->h, 1}});
    offset += size;
  }
  vmaFlushAllocation(ctx->allocator, staging_memory, 0, VK_WHOLE_SIZE);
  barrier(ctx->transfer_cmd, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  vkEndCommandBuffer(ctx->transfer_cmd);
  vkQueueSubmit(ctx->queue, 1,
                &(VkSubmitInfo){.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &ctx->transfer_cmd},
                ctx->transfer_fence);
  vkWaitForFences(ctx->device, 1, &ctx->transfer_fence, VK_TRUE, UINT64_MAX);
  vkResetFences(ctx->device, 1, &ctx->transfer_fence);
  vmaDestroyBuffer(ctx->allocator, staging, staging_memory);

  if (!atlas_set) atlas_set = igImplVulkan_AddTexture(env->usr->r->linear_sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  for (int i = 0; i < pending_count; i++) {
    pictures[pending[i].picture].ready = true;
    free(pending[i].pixels);
  }
  pending_count = 0;
}

void picture_atlas_destroy(tenv* env) {
  for (int i = 0; i < pending_count; i++) free(pending[i].pixels);
  pending_count = 0;
  memset(pictures, 0, sizeof(pictures));
  memset(grid, 0, sizeof(grid));
  if (!image) return;
  vkDeviceWaitIdle(env->ctx->device);
  if (atlas_set) igImplVulkan_RemoveTexture(atlas_set);
  vkDestroyImageView(env->ctx->device, view, NULL);
  vmaDestroyImage(env->ctx->allocator, image, memory);
  atlas_set = VK_NULL_HANDLE;
  view = VK_NULL_HANDLE;
  image = VK_NULL_HANDLE;
}
