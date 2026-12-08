#ifndef RENDERER_H
#define RENDERER_H

#include <stdalign.h>

#include "bg_renderer.h"
#include "fd_renderer.h"
#include "bp_renderer.h"
#include "bst_renderer.h"
#include "bd_renderer.h"
#include "mm_renderer.h"
#include "spr_renderer.h"
#include "texture.h"
#include "animated_background.h"

typedef struct renderer_image_data {
  VkFramebuffer framebuffer;
  VkImage color;
  VkImageView color_view;
  VkImageView color_view_alpha;
  VmaAllocation memory;
  VkImage depth;
  VkImageView depth_view;
  VmaAllocation depth_memory;
} renderer_image_data;

typedef struct renderer {
  struct {
    alignas(8) vec2 viewport;
    alignas(8) vec2 bg_size;
    alignas(16) vec3 bg_color;
    alignas(16) vec3 bd_color;
    alignas(16) vec4 minimap_circ; // x, y, width, height
    alignas(8) vec2 view;
    alignas(8) vec2 lview;
    alignas(4) float zoom;
    alignas(4) float bg_opacity;
    alignas(4) float bg_scale;
    alignas(4) float bd_opacity;
    alignas(4) float bd_radius;
    alignas(4) float grd;
    alignas(4) float max_minimap_size;
    alignas(4) float minimap_data_size;
    alignas(4) float minimap_opacity;
    alignas(4) float minimap_player_hidden; // A custom team marker replaces the built-in position dot.
    // The Galaxy as the game's background (bg.slang): the texture is drawn over the screen, not tiled over the world.
    alignas(4) float bg_screen;
    alignas(4) float star_density;
    alignas(4) float star_twinkle;
    alignas(4) float star_flares;
    alignas(4) float star_size;
    alignas(4) float star_time;
    alignas(4) float star_x;  // how far the stars have moved, in screen pixels
    alignas(4) float star_y;
    alignas(4) float bg_span;  // the screen texture covers this many screens
    alignas(4) float bg_shift_x;  // how far the camera has gone since it was made, in screen pixels
    alignas(4) float bg_shift_y;
    alignas(4) float bg_ratio;  // the zoom it was made at over the zoom now
    alignas(4) float star_scale;  // star pixels to a screen pixel
    alignas(4) float food_brightness;
    alignas(4) float food_shader;
    alignas(16) vec4 map_center_color;
    alignas(4) float map_center_radius;
    alignas(4) float classic;  // Classic Look: vlither 1.6's snakes, food and minimap (bp/fd/mm.slang)
  } global;

  texture* tex_atlas;
  texture* bg_tex;
  texture* bg_custom;  // the player's own game background, when one is set
  animated_background* bg_animated;  // what moves bg_custom on, when it is a GIF or an MP4
  texture* food_shape; // the player's own food shape (the Custom food shader), when one is set
  // When its width is above 0: the only part of the window the scene is drawn in (x, y, width, height in
  // window pixels). The settings' preview draws its small scene there and nowhere else.
  float clip[4];
  bool recording_skin;
  // A scene with nothing in it (the menus) is neither rendered nor drawn as a picture: two full-screen passes
  // for a plain colour cost phones a lot of frame time. scene_shown is set by ui_viewport from the last frame.
  bool scene_shown, scene_was_empty;
  // Direct: the scene is drawn straight into the window pass (renderer_render_direct), no picture of it.
  // scene_image_wanted: something samples the off-screen picture this frame anyway (the settings preview).
  bool scene_direct, scene_image_wanted;

  VkSampler linear_sampler;
  VkSampler nearest_sampler;

  VkRenderPass render_pass;
  VkDescriptorSetLayout global_set_layout;
  VkDescriptorSet* global_set;
  tdbuffer* global_buffer;
  VkPipelineLayout pipeline_layout;
  renderer_image_data* images;
  ivec2 size;
  tbuffer* quad_buffer;

  bg_renderer* bgr;
  fd_renderer* fdr;
  bst_renderer* bsta;
  bp_renderer* bpr;
  bst_renderer* bstb;
  bd_renderer* bdr;
  bp_renderer* astr;
  mm_renderer* mmr;
  spr_renderer* cr;
} renderer;

renderer* renderer_create(tenv* env);
void renderer_render(renderer* r, tcontext* ctx, vec4 clear_color);
// Whether renderer_copy_to_window can be used with this window.
bool renderer_window_copy_supported(const tcontext* ctx);
// Copies the scene just rendered straight onto the window image, stretched to
// the window's size, and leaves that image ready for tcontext_continue. It
// replaces clearing the window and drawing the scene on it as a blended
// picture: one clear and one read of the whole window less in every frame.
// Called between renderer_render and the window render pass.
void renderer_copy_to_window(renderer* r, tcontext* ctx);
// Tiles the image in filename as the game background; NULL restores the
// default. Returns whether the custom image is now the one drawn.
bool renderer_set_background(renderer* r, tcontext* ctx, const char* filename);
// A background made by the game itself: a texture of w x h that renderer_upload_background fills.
bool renderer_set_background_generated(renderer* r, tcontext* ctx, int w, int h);
void renderer_upload_background(renderer* r, tcontext* ctx, const uint8_t* rgba);
// Once a frame while in a game: an animated game background's frame due now onto its texture.
bool renderer_update_background(renderer* r, tcontext* ctx);
// The image in filename (its alpha is the shape) is what the Custom food shader draws; NULL for none.
// Returns whether the shape is now the one drawn.
bool renderer_set_food_shape(renderer* r, tcontext* ctx, const char* filename);
void renderer_render_cursor(renderer* r, tcontext* ctx);
void renderer_destroy(renderer* r, tcontext* ctx);
void renderer_resize(renderer* r, tcontext* ctx, ivec2 size);
void renderer_clear_instances(renderer* r);
bool renderer_scene_empty(const renderer* r);
// Phones (tcontext window_depth): one full-screen pass less, and no off-screen picture to write and read back.
// Needs the scene at the window's own size (no Resolution scale).
bool renderer_direct_supported(const renderer* r, const tcontext* ctx);
// Before the window pass begins (uploads), then inside it right after tcontext_clear.
void renderer_direct_prepare(renderer* r, tcontext* ctx);
void renderer_render_direct(renderer* r, tcontext* ctx);
void renderer_recording_mode(renderer* r,int mode);
void renderer_recording_pass(renderer* r,bool recorded);

#endif
