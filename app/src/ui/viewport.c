#include "viewport.h"

#include <math.h>

#include "../user.h"

// Whether the scene reaches the window by a copy (new) or as a picture drawn
// by the interface over a cleared window (old). Read once a frame, in trender.
// Measured on a 2560x1600 screen, the copy was no faster (683 against 694 FPS),
// so the old method stays the default; F10 switches to the copy.
bool vlither_window_copy = false;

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
  ivec2 render_size = {
      GLM_MAX(1, (int)lroundf(ctx->size[0] * scale)),
      GLM_MAX(1, (int)lroundf(ctx->size[1] * scale)),
  };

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