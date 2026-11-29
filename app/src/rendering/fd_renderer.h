#ifndef FD_RENDERER_H
#define FD_RENDERER_H

#include <thermite.h>

typedef struct fd_instance {
  vec3s circle;
  vec4s color;
  float flicker;
  float rotation; // Stable per-entity angle in radians.
  float shape; // Custom atlas tile; -1 for the separate Scared Face image.
} fd_instance;

// A pipeline for each Food Shader, in the order of the setting's list (FD_SHAPES of them), and after
// those the one of the neon glow, which is no shape but a layer drawn with whichever shape is chosen.
enum { FD_SOLID, FD_RINGS, FD_SQUARE, FD_TRIANGLE, FD_HOLLOW_SQUARE, FD_CUSTOM, FD_SHAPES, FD_NEON = FD_SHAPES, FD_PIPELINES };
// The Food Shader setting has one value more than there are shapes: the Scared Face, a drawing that comes
// with the game and is drawn by the pipeline of the player's own (FD_CUSTOM).
enum { FD_TYPE_FACE = FD_SHAPES, FD_TYPES };

typedef struct fd_renderer {
  VkPipeline pipelines[FD_PIPELINES];
  tdbuffer* instance_buffer;
  tdbuffer* p_instance_buffer;
  fd_instance* instances;
  fd_instance* p_instances;
  int max_instances;
  int num_instances;
  int num_p_instances;
  int max_p_instances;
  int pipeline_idx;
  bool neon; // the glow layer is drawn with the food
} fd_renderer;

fd_renderer* fd_renderer_create(tcontext* ctx, int max_instance, int max_p_instances,
                                VkPipelineLayout layout, VkRenderPass pass);
void fd_renderer_push(fd_renderer* r, const fd_instance* instance);
void fd_renderer_push_p(fd_renderer* r, const fd_instance* instance);
void fd_renderer_render(fd_renderer* r, tcontext* ctx);
void fd_renderer_destroy(fd_renderer* r, tcontext* ctx);

#endif