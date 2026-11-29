#ifndef BP_RENDERER_H
#define BP_RENDERER_H

#include <thermite.h>

typedef struct bp_instance {
  vec4s circle;
  vec4s uv_rect;
  vec4s color;
  // Nonzero for see-through snakes, which cover each pixel once: the layer
  // from bp_renderer_next_layer(), negated for the soft-rim pass.
  float depth;
} bp_instance;

typedef struct bp_renderer {
  VkPipeline pipeline;
  VkPipeline once_pipeline;
  int layers;
  tdbuffer* instance_buffer;
  bp_instance* instances;
  int max_instances;
  int num_instances;
  // 0 common, 1 live only, 2 capture only. Both immutable variants share one
  // upload buffer; draw ranges select the pass without changing shaders.
  unsigned char* recording_masks;
  int recording_mode;
  bool recorded_pass;
} bp_renderer;

bp_renderer* bp_renderer_create(tcontext* ctx, int max_instances,
                                VkPipelineLayout layout, VkRenderPass pass);
float bp_renderer_next_layer(bp_renderer* r);
void bp_renderer_push(bp_renderer* r, const bp_instance* instance);
void bp_renderer_render(bp_renderer* r, tcontext* ctx);
void bp_renderer_destroy(bp_renderer* r, tcontext* ctx);

#endif
