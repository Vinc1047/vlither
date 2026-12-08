#include "viewport.h"

#include <math.h>

#include "../user.h"

// Whether the scene reaches the window by a copy (new) or as a picture drawn
// by the interface over a cleared window (old). Read once a frame, in trender.
// Measured on a 2560x1600 screen, the copy was no faster (683 against 694 FPS),
// so the old method stays the default; F10 switches to the copy.
bool vlither_window_copy = false;

#ifdef __ANDROID__
static const float auto_scales[] = {1.f, .8f, .65f, .5f};
static unsigned auto_scale_level;

float ui_viewport_auto_scale(void) {
  return auto_scales[auto_scale_level];
}

void ui_viewport_sample_gpu(tenv* env, double elapsed, double fence, bool playing) {
  static double window_time, slow_gpu_time;
  if (!env->usr->usrs.resolution_auto) auto_scale_level = 0;
  if (!env->usr->usrs.resolution_auto || !playing || elapsed <= 0 || elapsed > .25 ||
      auto_scale_level + 1 == sizeof(auto_scales) / sizeof(auto_scales[0])) {
    window_time = slow_gpu_time = 0;
    return;
  }
  window_time += elapsed;
  if (elapsed > .0205 && fence > .20 * elapsed) slow_gpu_time += elapsed;
  if (window_time < 2.5) return;
  // When slow frames spend a substantial share on GPU fences, lower the scene size for this session.
  // Acquire/present waits alone can be the display pacing the game.
  if (slow_gpu_time > .65 * window_time) {
    auto_scale_level++;
    ui_viewport_request_resize(env);
  }
  window_time = slow_gpu_time = 0;
}
#endif

void ui_viewport_init(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;

  usr->viewport_widget.resize_pending = false;
  usr->viewport_widget.scene = malloc(ctx->fif * sizeof(VkDescriptorSet));
  for (int i = 0; i < ctx->fif; i++)
    usr->viewport_widget.scene[i] = igImplVulkan_AddTexture(
        usr->r->linear_sampler, usr->r->images[i].color_view_alpha,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void ui_viewport(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  ImGuiStyle* style = igGetStyle();

  // New render method: the scene is copied onto the window before the
  // interface is drawn (renderer_copy_to_window, in trender), so there is no
  // picture of it to draw here. F10 switches back to the old method below.
  usr->r->scene_shown = !usr->r->scene_was_empty;
  usr->r->scene_image_wanted = false;
  usr->r->scene_direct = usr->r->scene_shown && !vlither_window_copy && renderer_direct_supported(usr->r, ctx);
  if (!usr->r->scene_shown || usr->r->scene_direct) return;
  if (vlither_window_copy && renderer_window_copy_supported(ctx)) return;

  // old render method: the scene as a picture over the whole window, behind
  // everything else of the interface.
  ImDrawList_AddImage(
      igGetBackgroundDrawList(igGetMainViewport()),
      (ImTextureRef){
          NULL, (ImTextureID)usr->viewport_widget.scene[ctx->current_frame]},
      (ImVec2){}, (ImVec2){env->wnd->size[0], env->wnd->size[1]},
      (ImVec2){0, 0}, (ImVec2){1, 1}, igGetColorU32_Vec4((ImVec4){1, 1, 1, 1}));
}

void ui_viewport_resize(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  float scale = usr->usrs.resolution_auto ? 1.0f : usr->usrs.resolution_scale;
#ifdef __ANDROID__
  if (usr->usrs.resolution_auto) scale = ui_viewport_auto_scale();
#endif
  ivec2 render_size = {
      GLM_MAX(1, (int)lroundf(ctx->size[0] * scale)),
      GLM_MAX(1, (int)lroundf(ctx->size[1] * scale)),
  };

  if (usr->r->size[0] == render_size[0] && usr->r->size[1] == render_size[1]) return;
  renderer_resize(usr->r, ctx, render_size);
  for (int i = 0; i < ctx->fif; i++)
    igImplVulkan_RemoveTexture(usr->viewport_widget.scene[i]);
  for (int i = 0; i < ctx->fif; i++)
    usr->viewport_widget.scene[i] = igImplVulkan_AddTexture(
        usr->r->linear_sampler, usr->r->images[i].color_view_alpha,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void ui_viewport_request_resize(tenv* env) {
  env->usr->viewport_widget.resize_pending = true;
}

void ui_viewport_destroy(tenv* env) {
  tuser_data* usr = env->usr;
  free(usr->viewport_widget.scene);
}