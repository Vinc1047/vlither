#include "game_layout_media.h"

#include <math.h>
#include <external/stb/stb_image.h>

#include "../cimgui/cimgui_impl.h"
#include "../localization.h"
#include "../native_dialog.h"
#include "../rendering/animated_background.h"

#define MEDIA_PATH "app/res/user/layout-media-%016llX"

typedef struct {
  uint64_t asset;
  texture* tex;
  animated_background* animation;
  VkDescriptorSet set;
  int updated_frame;
} layout_texture;

static layout_texture textures[GAME_LAYOUT_MEDIA_COUNT];

static void release(tenv* env, layout_texture* media) {
  if (media->tex) {
    vkDeviceWaitIdle(env->ctx->device);
    if (media->set) igImplVulkan_RemoveTexture(media->set);
  }
  animated_background_close(env->ctx, media->animation);
  if (media->tex) destroy_texture(env->ctx, media->tex);
  *media = (layout_texture){0};
}

void ui_layout_media_shutdown(tenv* env) {
  for (int slot = 0; slot < GAME_LAYOUT_MEDIA_COUNT; slot++) release(env, &textures[slot]);
}

static layout_texture* media_texture(tenv* env, int slot, uint64_t asset) {
  layout_texture* media = &textures[slot];
  if (media->asset == asset || !asset) return media->asset == asset ? media : NULL;
  release(env, media);
  media->asset = asset;
  char path[100];
  snprintf(path, sizeof(path), MEDIA_PATH ".mp4", (unsigned long long)asset);
  FILE* file = fopen(path, "rb");
  if (!file) {
    snprintf(path, sizeof(path), MEDIA_PATH ".image", (unsigned long long)asset);
    file = fopen(path, "rb");
  }
  if (!file) return media;
  fclose(file);
  if (animated_background_file(path)) {
    media->animation = animated_background_open(env->ctx, path, &media->tex);
  } else {
    int w, h, channels;
    if (stbi_info(path, &w, &h, &channels) && w > 0 && h > 0 && w <= 4096 && h <= 4096) {
      unsigned char* pixels = stbi_load(path, &w, &h, &channels, 4);
      if (pixels) media->tex = create_texture_from_pixels(env->ctx, pixels, w, h);
      stbi_image_free(pixels);
    }
  }
  return media;
}

static void update_media(tenv* env, layout_texture* media) {
  if (media->animation && media->updated_frame != igGetFrameCount()) {
    media->tex = animated_background_update(env->ctx, media->animation);
    media->updated_frame = igGetFrameCount();
  }
  if (media->tex && !media->set)
    media->set = igImplVulkan_AddTexture(env->usr->r->linear_sampler, media->tex->view,
                                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

ImVec2 ui_layout_media_size(tenv* env, int slot, uint64_t asset) {
  layout_texture* media = media_texture(env, slot, asset);
  if (!media) return (ImVec2){160, 90};
  update_media(env, media);
  if (!media->tex) return (ImVec2){160, 90};
  float w = media->tex->size[0], h = media->tex->size[1];
  float fit = fminf(1, 300 / fmaxf(w, h));
  return (ImVec2){w * fit,h * fit};
}

bool ui_layout_media_draw(tenv* env, ImDrawList* draw, int slot, uint64_t asset, ImVec2 at, ImVec2 size) {
  layout_texture* media = media_texture(env, slot, asset);
  if (!media) return false;
  update_media(env, media);
  if (!media->tex || !media->set) return false;
  ImDrawList_AddImage(draw, (ImTextureRef){NULL,(ImTextureID)media->set}, at,
      (ImVec2){at.x + size.x,at.y + size.y}, (ImVec2){0,0}, (ImVec2){1,1}, 0xffffffff);
  return true;
}

void ui_layout_media_live(tenv* env, const game_layout* layout) {
  bool assist = env->usr->usrs.hotkeys[HOTKEY_ASSIST].active;
  float width = env->ctx->size[0] - 16, height = env->ctx->size[1] - 16;
  for (int slot = 0; slot < GAME_LAYOUT_MEDIA_COUNT; slot++) {
    const hud_media* media = &layout->media[slot];
    if (!media->asset || (media->hidden & (1u << assist))) continue;
    ImVec2 size = ui_layout_media_size(env, slot, media->asset);
    size.x *= game_layout_scale(media->scale.x);
    size.y *= game_layout_scale(media->scale.y);
    ImVec2 at = {game_layout_axis(media->position.x, 8, width, size.x, 8 + (width-size.x)*.5f),
                 game_layout_axis(media->position.y, 8, height, size.y, 8 + (height-size.y)*.5f)};
    ui_layout_media_draw(env, igGetWindowDrawList(), slot, media->asset, at, size);
  }
}

int ui_layout_media_import(tenv* env, int slot, uint64_t* asset) {
#ifdef _WIN32
  wchar_t file_path[1024] = {0}, filter[192] = {0};
  LocalizeNativeText("TEXT_LAYOUT_MEDIA_FILES", filter, 140);
  wcscpy(filter + wcslen(filter) + 1, L"*.png;*.jpg;*.jpeg;*.gif;*.mp4;*.mov");
  OPENFILENAMEW dialog = {.lStructSize = sizeof(dialog), .lpstrFile = file_path, .nMaxFile = 1024,
                        .lpstrFilter = filter, .Flags = OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR};
  if (!native_open_file(&dialog)) return CommDlgExtendedError() ? -1 : 0;
  FILE* source = _wfopen(file_path, L"rb");
  if (!source) return -1;
  _fseeki64(source, 0, SEEK_END);
  long long length = _ftelli64(source);
  rewind(source);
  unsigned char signature[12] = {0};
  size_t got = fread(signature, 1, sizeof(signature), source);
  rewind(source);
  bool video = got >= 8 && !memcmp(signature + 4, "ftyp", 4);
  if (!video) {
    int w, h, channels;
    bool valid = stbi_info_from_file(source, &w, &h, &channels) && w > 0 && h > 0 && w <= 4096 && h <= 4096;
    rewind(source);
    if (!valid) { fclose(source); return -1; }
  }
  if (length <= 0 || length > (video ? 512ll : 100ll) * 1024 * 1024) {
    fclose(source);
    return -1;
  }

  char temp[104], destination[100];
  snprintf(temp, sizeof(temp), "app/res/user/layout-media-%lu.tmp", (unsigned long)GetCurrentProcessId());
  FILE* out = fopen(temp, "wb");
  if (!out) { fclose(source); return -1; }
  mg_sha256_ctx hash;
  mg_sha256_init(&hash);
  unsigned char chunk[32768], digest[32];
  size_t n;
  bool ok = true;
  long long copied = 0;
  while ((n = fread(chunk, 1, sizeof(chunk), source)) > 0) {
    copied += n;
    if (copied > length || fwrite(chunk, 1, n, out) != n) { ok = false; break; }
    mg_sha256_update(&hash, chunk, n);
  }
  ok = ok && !ferror(source) && copied == length;
  fclose(source);
  if (fclose(out)) ok = false;
  mg_sha256_final(digest, &hash);
  uint64_t id = 0;
  for (int i = 0; i < 8; i++) id = (id << 8) | digest[i];
  if (!id) id = 1;
  snprintf(destination, sizeof(destination), video ? MEDIA_PATH ".mp4" : MEDIA_PATH ".image", (unsigned long long)id);
  if (ok && !MoveFileExA(temp, destination, MOVEFILE_WRITE_THROUGH)) ok = GetFileAttributesA(destination) != INVALID_FILE_ATTRIBUTES;
  remove(temp);
  if (!ok) return -1;
  if (textures[slot].asset == id && !textures[slot].set) release(env, &textures[slot]);
  layout_texture* media = media_texture(env, slot, id);
  if (!media || !media->set) return -1;
  *asset = id;
  return 1;
#else
  (void)env; (void)slot; (void)asset;
  return -1;
#endif
}
