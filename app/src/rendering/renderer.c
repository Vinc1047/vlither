#include <math.h>
#include <string.h>

#include "../user.h"

void _create_image_data(renderer* r, tcontext* ctx, ivec2 size) {
  glm_ivec2_copy(size, r->size);
#ifdef __ANDROID__
  VkFormat format = ctx->surface_format.format;
#else
  VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
#endif
  for (int i = 0; i < ctx->fif; i++) {
    vmaCreateImage(
        ctx->allocator,
        &(VkImageCreateInfo){
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .pNext = NULL,
            .flags = 0,
            .imageType = VK_IMAGE_TYPE_2D,
            .format = format,
            .extent = {.width = size[0], .height = size[1], .depth = 1},
            .mipLevels = 1,
            .arrayLayers = 1,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = VK_IMAGE_TILING_OPTIMAL,
            // old render method: the scene was only ever sampled (by the
            // interface, as a picture over the window).
            // .usage = VK_IMAGE_USAGE_SAMPLED_BIT |
            //          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
            // Transfer source as well, for renderer_copy_to_window.
            .usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .queueFamilyIndexCount = 0,
            .pQueueFamilyIndices = NULL,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED},
        &(VmaAllocationCreateInfo){
            .flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT,
            .usage = VMA_MEMORY_USAGE_AUTO,
            .priority = 1.0f},
        &r->images[i].color, &r->images[i].memory, NULL);
    vkCreateImageView(
        ctx->device,
        &(VkImageViewCreateInfo){
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .pNext = NULL,
            .flags = 0,
            .image = r->images[i].color,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = format,
            .components = {.r = VK_COMPONENT_SWIZZLE_IDENTITY,
                           .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                           .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                           .a = VK_COMPONENT_SWIZZLE_IDENTITY},
            .subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                                 .baseMipLevel = 0,
                                 .levelCount = 1,
                                 .baseArrayLayer = 0,
                                 .layerCount = 1}},
        NULL, &r->images[i].color_view);

    vkCreateImageView(
        ctx->device,
        &(VkImageViewCreateInfo){
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .pNext = NULL,
            .flags = 0,
            .image = r->images[i].color,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = format,
            .components = {.r = VK_COMPONENT_SWIZZLE_R,
                           .g = VK_COMPONENT_SWIZZLE_G,
                           .b = VK_COMPONENT_SWIZZLE_B,
                           .a = VK_COMPONENT_SWIZZLE_ONE},
            .subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                                 .baseMipLevel = 0,
                                 .levelCount = 1,
                                 .baseArrayLayer = 0,
                                 .layerCount = 1}},
        NULL, &r->images[i].color_view_alpha);

    // Depth lets see-through snakes cover each pixel only once.
    vmaCreateImage(
        ctx->allocator,
        &(VkImageCreateInfo){
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .imageType = VK_IMAGE_TYPE_2D,
            .format = VK_FORMAT_D16_UNORM,
            .extent = {.width = size[0], .height = size[1], .depth = 1},
            .mipLevels = 1,
            .arrayLayers = 1,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = VK_IMAGE_TILING_OPTIMAL,
            .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED},
        &(VmaAllocationCreateInfo){
            .flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT,
            .usage = VMA_MEMORY_USAGE_AUTO,
            .priority = 1.0f},
        &r->images[i].depth, &r->images[i].depth_memory, NULL);
    vkCreateImageView(
        ctx->device,
        &(VkImageViewCreateInfo){
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = r->images[i].depth,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = VK_FORMAT_D16_UNORM,
            .subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
                                 .baseMipLevel = 0,
                                 .levelCount = 1,
                                 .baseArrayLayer = 0,
                                 .layerCount = 1}},
        NULL, &r->images[i].depth_view);

    vkCreateFramebuffer(ctx->device,
                        &(VkFramebufferCreateInfo){
                            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
                            .pNext = NULL,
                            .flags = 0,
                            .renderPass = r->render_pass,
                            .attachmentCount = 2,
                            .pAttachments =
                                (VkImageView[]){r->images[i].color_view,
                                                r->images[i].depth_view},
                            .width = size[0],
                            .height = size[1],
                            .layers = 1},
                        NULL, &r->images[i].framebuffer);
  }
}

void _destroy_image_data(renderer* r, tcontext* ctx) {
  for (int i = 0; i < ctx->fif; i++) {
    vkDestroyFramebuffer(ctx->device, r->images[i].framebuffer, NULL);
    vkDestroyImageView(ctx->device, r->images[i].depth_view, NULL);
    vmaDestroyImage(ctx->allocator, r->images[i].depth, r->images[i].depth_memory);
    vkDestroyImageView(ctx->device, r->images[i].color_view_alpha, NULL);
    vkDestroyImageView(ctx->device, r->images[i].color_view, NULL);
    vmaDestroyImage(ctx->allocator, r->images[i].color, r->images[i].memory);
  }
}

renderer* renderer_create(tenv* env) {
  tcontext* ctx = env->ctx;
  tuser_data* usr = env->usr;
  renderer* r = malloc(sizeof(renderer));
  // No game background of the player's own until one is set. Left unset, this held
  // whatever the memory held before, and closing the game destroyed that as a texture.
  r->bg_custom = NULL;
  r->bg_animated = NULL;
  r->food_shape = NULL;
  memset(r->clip, 0, sizeof(r->clip));

  vkCreateSampler(
      ctx->device,
      &(VkSamplerCreateInfo){.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                             .pNext = NULL,
                             .flags = 0,
                             .magFilter = VK_FILTER_LINEAR,
                             .minFilter = VK_FILTER_LINEAR,
                             .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
                             .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                             .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                             .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                             .maxLod = VK_LOD_CLAMP_NONE},
      NULL, &r->linear_sampler);

  vkCreateSampler(ctx->device,
                  &(VkSamplerCreateInfo){
                      .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                      .pNext = NULL,
                      .flags = 0,
                      .magFilter = VK_FILTER_NEAREST,
                      .minFilter = VK_FILTER_NEAREST,
                      .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                      .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
                      .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
                      .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
                      .borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK,
                      .maxLod = VK_LOD_CLAMP_NONE},
                  NULL, &r->nearest_sampler);

  r->bg_tex = create_mipmap_texture(ctx, "app/res/textures/background_4k.png");
  r->tex_atlas = create_mipmap_texture(ctx, "app/res/textures/tex_atlas_8k.png");

#ifdef __ANDROID__
  r->render_pass = tcontext_create_scene_pass(ctx);
#else
  vkCreateRenderPass(
      ctx->device,
      &(VkRenderPassCreateInfo){
          .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
          .pNext = NULL,
          .flags = 0,
          .attachmentCount = 2,
          .pAttachments =
              (VkAttachmentDescription[]){
                  {.flags = 0,
                   .format = VK_FORMAT_R8G8B8A8_UNORM,
                   .samples = VK_SAMPLE_COUNT_1_BIT,
                   .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                   .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                   .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                   .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                   .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                   .finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                  {.flags = 0,
                   .format = VK_FORMAT_D16_UNORM,
                   .samples = VK_SAMPLE_COUNT_1_BIT,
                   .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                   .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                   .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                   .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                   .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                   .finalLayout =
                       VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}},
          .subpassCount = 1,
          .pSubpasses =
              &(VkSubpassDescription){
                  .flags = 0,
                  .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
                  .inputAttachmentCount = 0,
                  .pInputAttachments = NULL,
                  .colorAttachmentCount = 1,
                  .pColorAttachments =
                      &(VkAttachmentReference){
                          .attachment = 0,
                          .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
                  .pDepthStencilAttachment =
                      &(VkAttachmentReference){
                          .attachment = 1,
                          .layout =
                              VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}},
          .dependencyCount = 0,
          .pDependencies = NULL},
      NULL, &r->render_pass);
#endif

  r->images = malloc(sizeof(renderer_image_data) * ctx->fif);
  _create_image_data(r, ctx, ctx->size);
  vec2 quad_data[4] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
  r->quad_buffer = tbuffer_create(ctx, quad_data, sizeof(quad_data),
                                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);

  vkCreateDescriptorSetLayout(
      ctx->device,
      &(VkDescriptorSetLayoutCreateInfo){
          .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
          .pNext = NULL,
          .flags = 0,
          .bindingCount = 5,
          .pBindings =
              (VkDescriptorSetLayoutBinding[]){
                  {.binding = 0,
                   .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                   .descriptorCount = 1,
                   .stageFlags = VK_SHADER_STAGE_VERTEX_BIT |
                                 VK_SHADER_STAGE_FRAGMENT_BIT},
                  {.binding = 1,
                   .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                   .descriptorCount = 1,
                   .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
                  {.binding = 2,
                   .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                   .descriptorCount = 1,
                   .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
                  {.binding = 3,
                   .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                   .descriptorCount = 1,
                   .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
                  {.binding = 4,
                   .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                   .descriptorCount = 1,
                   .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT}}},
      NULL, &r->global_set_layout);

  vkCreatePipelineLayout(
      ctx->device,
      &(VkPipelineLayoutCreateInfo){
          .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
          .pNext = NULL,
          .flags = 0,
          .setLayoutCount = 1,
          .pSetLayouts = &r->global_set_layout,
          .pushConstantRangeCount = 0,
          .pPushConstantRanges = NULL},
      NULL, &r->pipeline_layout);

  r->mmr = mm_renderer_create(ctx, r->pipeline_layout, r->render_pass);

  r->global_set = malloc(ctx->fif * sizeof(VkDescriptorSet));
  VkDescriptorSetLayout* layouts =
      malloc(ctx->fif * sizeof(VkDescriptorSetLayout));
  for (int i = 0; i < ctx->fif; i++) {
    layouts[i] = r->global_set_layout;
  }

  vkAllocateDescriptorSets(
      ctx->device,
      &(VkDescriptorSetAllocateInfo){
          .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
          .pNext = NULL,
          .descriptorPool = ctx->descriptor_pool,
          .descriptorSetCount = ctx->fif,
          .pSetLayouts = layouts},
      r->global_set);
  free(layouts);

  // Screen-space game coordinates stay in window pixels even when the
  // off-screen scene target is rendered at a reduced resolution.
  r->global.viewport[0] = ctx->size[0];
  r->global.viewport[1] = ctx->size[1];
  r->global.bg_size[0] = r->bg_tex->size[0];
  r->global.bg_size[1] = r->bg_tex->size[1];
  r->global.bg_color[0] = 1;
  r->global.bg_color[1] = 1;
  r->global.bg_scale = 1;
  r->global.bg_color[2] = 1;
  r->global.bd_color[0] = 1;
  r->global.bd_color[1] = 1;
  r->global.bd_color[2] = 1;
  r->global.bg_opacity = 0;
  r->global.food_brightness = 1.0f;
  r->global.food_shader = FD_SOLID;
  r->global.bd_opacity = 0;
  r->global.view[0] = 0;
  r->global.view[1] = 0;
  r->global.zoom = 1;
  r->global.bd_radius = 1;
  r->global.grd = 1;
  r->global.max_minimap_size = MAX_MINIMAP_SIZE;
  r->global.minimap_data_size = 136;
  r->global.minimap_circ[0] = 0;
  r->global.minimap_circ[1] = 0;
  r->global.minimap_circ[2] = 256;
  r->global.minimap_circ[3] = 256;
  r->global.minimap_opacity = 1;
  r->global.minimap_player_hidden = 0;
  r->global.classic = 0;
  r->global.lview[0] = -1;
  r->global.lview[1] = -1;

  r->global_buffer = tdbuffer_create(ctx, &r->global, sizeof(r->global),
                                     VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);

  for (int i = 0; i < ctx->fif; i++)
    vkUpdateDescriptorSets(
        ctx->device, 5,
        (VkWriteDescriptorSet[]){
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = NULL,
                .dstSet = r->global_set[i],
                .dstBinding = 0,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .pBufferInfo =
                    &(VkDescriptorBufferInfo){r->global_buffer[i].handle, 0,
                                              sizeof(r->global)},
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = NULL,
                .dstSet = r->global_set[i],
                .dstBinding = 1,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo =
                    &(VkDescriptorImageInfo){
                        r->linear_sampler, r->tex_atlas->view,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = NULL,
                .dstSet = r->global_set[i],
                .dstBinding = 2,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo =
                    &(VkDescriptorImageInfo){
                        r->linear_sampler, r->bg_tex->view,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = NULL,
                .dstSet = r->global_set[i],
                .dstBinding = 3,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo =
                    &(VkDescriptorImageInfo){
                        r->nearest_sampler, r->mmr->minimap_tex[i]->view,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            },
            {
                // The player's own food shape. Until one is set the atlas stands in, as a binding
                // may not be left empty.
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = NULL,
                .dstSet = r->global_set[i],
                .dstBinding = 4,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo =
                    &(VkDescriptorImageInfo){
                        r->linear_sampler, r->tex_atlas->view,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            }},
        0, NULL);

  r->bgr = bg_renderer_create(ctx, r->pipeline_layout, r->render_pass);
  r->bstb = bst_renderer_create(ctx, MAX_BOOST_INSTANCES, r->pipeline_layout, r->render_pass);
  r->bpr = bp_renderer_create(ctx, MAX_SPRITE_INSTANCES, r->pipeline_layout, r->render_pass);
  r->bsta = bst_renderer_create(ctx, MAX_BOOST_INSTANCES, r->pipeline_layout, r->render_pass);
  r->fdr = fd_renderer_create(ctx, MAX_FOOD_INSTANCES, MAX_PREYS, r->pipeline_layout, r->render_pass);
  r->bdr = bd_renderer_create(ctx, r->pipeline_layout, r->render_pass);
  r->astr = bp_renderer_create(ctx, 2, r->pipeline_layout, r->render_pass);
  r->cr = spr_renderer_create(ctx, 1, r->pipeline_layout, env->ctx->renderpass);

  return r;
}

static void background_release(renderer* r, tcontext* ctx) {
  vkDeviceWaitIdle(ctx->device);
  animated_background_close(ctx, r->bg_animated);
  r->bg_animated = NULL;
  if (r->bg_custom) destroy_texture(ctx, r->bg_custom);
  r->bg_custom = NULL;
}
static void background_bind(renderer* r, tcontext* ctx);
bool renderer_set_background(renderer* r, tcontext* ctx, const char* filename) {
  background_release(r, ctx);
  // A GIF or an MP4 moves; any other picture is read once.
  if (filename && animated_background_file(filename)) r->bg_animated = animated_background_open(ctx, filename, &r->bg_custom);
  else if (filename) r->bg_custom = create_menu_background_texture(ctx, filename);
  background_bind(r, ctx);
  return r->bg_custom != NULL;
}
bool renderer_set_background_generated(renderer* r, tcontext* ctx, int w, int h) {
  background_release(r, ctx);
  r->bg_animated = animated_texture_create(ctx, w, h, &r->bg_custom);
  background_bind(r, ctx);
  return r->bg_custom != NULL;
}
void renderer_upload_background(renderer* r, tcontext* ctx, const uint8_t* rgba) { animated_texture_upload(ctx, r->bg_animated, rgba); }
static void background_bind(renderer* r, tcontext* ctx) {
  texture* bg = r->bg_custom ? r->bg_custom : r->bg_tex;
  for (int i = 0; i < ctx->fif; i++)
    vkUpdateDescriptorSets(
        ctx->device, 1,
        &(VkWriteDescriptorSet){
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = r->global_set[i],
            .dstBinding = 2,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo = &(VkDescriptorImageInfo){
                r->linear_sampler, bg->view,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}},
        0, NULL);
  r->global.bg_size[0] = bg->size[0];
  r->global.bg_size[1] = bg->size[1];
}

bool renderer_update_background(renderer* r, tcontext* ctx) {
  texture* animated = animated_background_update(ctx, r->bg_animated);
  if (animated && !r->bg_custom) {
    vkDeviceWaitIdle(ctx->device);
    r->bg_custom = animated;
    background_bind(r, ctx);
  }
  return r->bg_custom != NULL;
}

bool renderer_set_food_shape(renderer* r, tcontext* ctx, const char* filename) {
  vkDeviceWaitIdle(ctx->device);
  if (r->food_shape) destroy_texture(ctx, r->food_shape);
  r->food_shape = filename ? create_mipmap_texture(ctx, filename) : NULL;
  texture* shape = r->food_shape ? r->food_shape : r->tex_atlas;
  for (int i = 0; i < ctx->fif; i++)
    vkUpdateDescriptorSets(
        ctx->device, 1,
        &(VkWriteDescriptorSet){
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = r->global_set[i],
            .dstBinding = 4,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo = &(VkDescriptorImageInfo){
                r->linear_sampler, shape->view,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}},
        0, NULL);
  return r->food_shape != NULL;
}

// Outside any render pass: the global values for this frame and the minimap's upload.
static void renderer_prepare(renderer* r, tcontext* ctx) {
  // Screen-space game coordinates stay in window pixels even when the
  // off-screen scene target is rendered at a reduced resolution.
  r->global.viewport[0] = ctx->size[0];
  r->global.viewport[1] = ctx->size[1];
  memcpy(r->global_buffer[ctx->current_frame].data, &r->global,
         sizeof(r->global));

  // old render method: the minimap was copied to the GPU every frame, in the
  // menus too.
  // mm_renderer_prerender(r->mmr, ctx);
  // Only while it is shown.
  if (r->global.minimap_opacity > 0) mm_renderer_prerender(r->mmr, ctx);
}

// bd.slang only shades outside the map's circle (a few pixels of soft edge inside it): when no screen corner
// is that far out, the full-screen blended pass draws nothing at all, which is nearly the whole game.
static bool border_on_screen(const renderer* r) {
  float zoom = r->global.zoom, w = r->global.viewport[0], h = r->global.viewport[1];
  if (!(zoom > 0)) return true;
  float cx = w * .5f + (r->global.grd - r->global.view[0]) * zoom, cy = h * .5f + (r->global.grd - r->global.view[1]) * zoom;
  float farthest = 0;
  for (int i = 0; i < 4; i++) {
    float dx = (i & 1 ? w : 0) - cx, dy = (i & 2 ? h : 0) - cy;
    farthest = fmaxf(farthest, sqrtf(dx * dx + dy * dy));
  }
  return farthest > zoom * r->global.bd_radius - 8; // EDGE_SOFTNESS is 2 px, kept well clear of it
}

// The scene's draws, into whichever pass is open: the scene's own (size = r->size) or the window's (direct).
static void renderer_draw(renderer* r, tcontext* ctx, const int size[2]) {
  tcontext_frame* fr = ctx->frames + ctx->current_frame;
  vkCmdBindVertexBuffers(fr->cmd, 0, 1, &r->quad_buffer->handle,
                         (VkDeviceSize[]){0});

  vkCmdSetViewport(fr->cmd, 0, 1, &(VkViewport){0, 0, size[0], size[1], 0, 1});
  VkRect2D scissor = {{0, 0}, {size[0], size[1]}};
  if (r->clip[2] > 0 && r->clip[3] > 0 && ctx->size[0] > 0 && ctx->size[1] > 0) {
    // Given in window pixels; the scene's own may be fewer or more of them.
    float sx = (float)size[0] / ctx->size[0], sy = (float)size[1] / ctx->size[1];
    int x0 = GLM_MAX(0, (int)floorf(r->clip[0] * sx)), y0 = GLM_MAX(0, (int)floorf(r->clip[1] * sy));
    int x1 = GLM_MIN(size[0], (int)ceilf((r->clip[0] + r->clip[2]) * sx)), y1 = GLM_MIN(size[1], (int)ceilf((r->clip[1] + r->clip[3]) * sy));
    scissor = (VkRect2D){{x0, y0}, {GLM_MAX(0, x1 - x0), GLM_MAX(0, y1 - y0)}};
  }
  vkCmdSetScissor(fr->cmd, 0, 1, &scissor);
  vkCmdBindDescriptorSets(fr->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          r->pipeline_layout, 0, 1,
                          &r->global_set[ctx->current_frame], 0, NULL);
  // old render method: the background was drawn over the whole screen even
  // at zero opacity (the menus, or Show background off), where it adds nothing.
  // bg_renderer_render(r->bgr, ctx);
  if (r->global.bg_opacity > 0 || r->global.map_center_color[3] > 0) bg_renderer_render(r->bgr, ctx);
  fd_renderer_render(r->fdr, ctx);
  bst_renderer_render(r->bstb, ctx);
  bp_renderer_render(r->bpr, ctx);
  bst_renderer_render(r->bsta, ctx);
  // old render method: likewise the map border, a full-screen shader.
  // bd_renderer_render(r->bdr, ctx);
  if (r->global.bd_opacity > 0 && border_on_screen(r)) bd_renderer_render(r->bdr, ctx);
  bp_renderer_render(r->astr, ctx);
  if (r->global.minimap_opacity > 0) mm_renderer_render(r->mmr, ctx);
}

void renderer_render(renderer* r, tcontext* ctx, vec4 clear_color) {
  tcontext_frame* fr = ctx->frames + ctx->current_frame;
  renderer_prepare(r, ctx);
  vkCmdBeginRenderPass(
      fr->cmd,
      &(VkRenderPassBeginInfo){
          .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
          .pNext = NULL,
          .renderPass = r->render_pass,
          .framebuffer = r->images[ctx->current_frame].framebuffer,
          .renderArea = {.offset = {0, 0}, .extent = {r->size[0], r->size[1]}},
          .clearValueCount = 2,
          .pClearValues =
              (VkClearValue[]){
                  {.color = {.float32 = {clear_color[0], clear_color[1],
                                         clear_color[2], clear_color[3]}}},
                  {.depthStencil = {1.0f, 0}}}},
      VK_SUBPASS_CONTENTS_INLINE);
  renderer_draw(r, ctx, r->size);
  vkCmdEndRenderPass(ctx->frames[ctx->current_frame].cmd);
}

bool renderer_direct_supported(const renderer* r, const tcontext* ctx) {
  return ctx->window_depth && r->size[0] == ctx->size[0] && r->size[1] == ctx->size[1];
}
void renderer_direct_prepare(renderer* r, tcontext* ctx) { renderer_prepare(r, ctx); }
void renderer_render_direct(renderer* r, tcontext* ctx) { renderer_draw(r, ctx, ctx->size); }

static void _image_barrier(VkCommandBuffer cmd, VkImage image,
                           VkImageLayout from, VkImageLayout to,
                           VkAccessFlags src_access, VkAccessFlags dst_access,
                           VkPipelineStageFlags src_stage,
                           VkPipelineStageFlags dst_stage) {
  vkCmdPipelineBarrier(
      cmd, src_stage, dst_stage, 0, 0, NULL, 0, NULL, 1,
      &(VkImageMemoryBarrier){
          .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
          .pNext = NULL,
          .srcAccessMask = src_access,
          .dstAccessMask = dst_access,
          .oldLayout = from,
          .newLayout = to,
          .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
          .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
          .image = image,
          .subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                               .baseMipLevel = 0,
                               .levelCount = 1,
                               .baseArrayLayer = 0,
                               .layerCount = 1}});
}

bool renderer_window_copy_supported(const tcontext* ctx) {
  return ctx->swapchain_writable;
}

void renderer_copy_to_window(renderer* r, tcontext* ctx) {
  VkCommandBuffer cmd = ctx->frames[ctx->current_frame].cmd;
  VkImage scene = r->images[ctx->current_frame].color;
  VkImage window = ctx->swapchain_frames[ctx->current_image].image;

  // The scene pass left its image ready to be sampled; the window image is
  // new to this frame, and nothing it held before is wanted.
  _image_barrier(cmd, scene, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_ACCESS_TRANSFER_READ_BIT,
                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_PIPELINE_STAGE_TRANSFER_BIT);
  // The frame waits for its window image at the colour output stage, so this
  // change of layout must start from that stage too.
  _image_barrier(cmd, window, VK_IMAGE_LAYOUT_UNDEFINED,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                 VK_ACCESS_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_PIPELINE_STAGE_TRANSFER_BIT);
  // Smoothed when the scene is rendered at another size than the window's
  // (Resolution scale), as the interface's picture of it was.
  bool same_size = r->size[0] == ctx->size[0] && r->size[1] == ctx->size[1];
  vkCmdBlitImage(
      cmd, scene, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, window,
      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
      &(VkImageBlit){
          .srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
          .srcOffsets = {{0, 0, 0}, {r->size[0], r->size[1], 1}},
          .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
          .dstOffsets = {{0, 0, 0}, {ctx->size[0], ctx->size[1], 1}}},
      same_size ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
  // The window image as tcontext_continue wants it, and the scene back as it was.
  _image_barrier(cmd, window, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                 VK_ACCESS_TRANSFER_WRITE_BIT,
                 VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                     VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_TRANSFER_BIT,
                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
  _image_barrier(cmd, scene, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
                 VK_PIPELINE_STAGE_TRANSFER_BIT,
                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

void renderer_render_cursor(renderer* r, tcontext* ctx) {
  tcontext_frame* fr = ctx->frames + ctx->current_frame;
  vkCmdBindVertexBuffers(fr->cmd, 0, 1, &r->quad_buffer->handle,
                         (VkDeviceSize[]){0});

  // The cursor is drawn to the window render pass, not the scaled scene.
  vkCmdSetViewport(fr->cmd, 0, 1,
                   &(VkViewport){0, 0, ctx->size[0], ctx->size[1]});
  vkCmdSetScissor(fr->cmd, 0, 1,
                  &(VkRect2D){{0, 0}, {ctx->size[0], ctx->size[1]}});
  vkCmdBindDescriptorSets(fr->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          r->pipeline_layout, 0, 1,
                          &r->global_set[ctx->current_frame], 0, NULL);

  spr_renderer_render(r->cr, ctx);
}

void renderer_destroy(renderer* r, tcontext* ctx) {
  spr_renderer_destroy(r->cr, ctx);
  bd_renderer_destroy(r->bdr, ctx);
  bp_renderer_destroy(r->astr, ctx);
  bst_renderer_destroy(r->bsta, ctx);
  bp_renderer_destroy(r->bpr, ctx);
  bst_renderer_destroy(r->bstb, ctx);
  fd_renderer_destroy(r->fdr, ctx);
  bg_renderer_destroy(r->bgr, ctx);
  tdbuffer_destroy(ctx, r->global_buffer);
  free(r->global_set);
  mm_renderer_destroy(r->mmr, ctx);
  vkDestroyPipelineLayout(ctx->device, r->pipeline_layout, NULL);
  vkDestroyDescriptorSetLayout(ctx->device, r->global_set_layout, NULL);
  tbuffer_destroy(ctx, r->quad_buffer);
  _destroy_image_data(r, ctx);
  vkDestroyRenderPass(ctx->device, r->render_pass, NULL);
  free(r->images);
  destroy_texture(ctx, r->tex_atlas);
  destroy_texture(ctx, r->bg_tex);
  animated_background_close(ctx, r->bg_animated);
  if (r->bg_custom) destroy_texture(ctx, r->bg_custom);
  if (r->food_shape) destroy_texture(ctx, r->food_shape);
  vkDestroySampler(ctx->device, r->nearest_sampler, NULL);
  vkDestroySampler(ctx->device, r->linear_sampler, NULL);
  free(r);
}

void renderer_resize(renderer* r, tcontext* ctx, ivec2 size) {
  vkQueueWaitIdle(ctx->queue);
  _destroy_image_data(r, ctx);
  _create_image_data(r, ctx, size);
}

bool renderer_scene_empty(const renderer* r) {
  return r->global.bg_opacity <= 0 && r->global.map_center_color[3] <= 0 && r->global.bd_opacity <= 0 &&
         r->global.minimap_opacity <= 0 &&
         !r->fdr->num_instances && !r->fdr->num_p_instances && !r->bstb->num_instances && !r->bpr->num_instances &&
         !r->bsta->num_instances && !r->astr->num_instances;
}

void renderer_clear_instances(renderer* r) {
  r->recording_skin=false;
  renderer_recording_mode(r,0);
  renderer_recording_pass(r,false);
  r->fdr->num_instances = 0;
  r->fdr->num_p_instances = 0;
  r->bsta->num_instances = 0;
  r->bpr->num_instances = 0;
  r->bstb->num_instances = 0;
  r->astr->num_instances = 0;
  r->cr->num_instances = 0;
}
void renderer_recording_mode(renderer* r,int mode) {
  r->bpr->recording_mode=r->bsta->recording_mode=r->bstb->recording_mode=mode;
}
void renderer_recording_pass(renderer* r,bool recorded) {
  r->bpr->recorded_pass=r->bsta->recorded_pass=r->bstb->recorded_pass=recorded;
}
