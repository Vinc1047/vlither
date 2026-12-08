#ifndef TCONTEXT_H
#define TCONTEXT_H

#include <vulkan/vulkan.h>

#include "../external/vma/vma.h"
#include "../framework/twindow.h"

typedef struct tcontext_frame {
  VkSemaphore present_complete;
  VkFence wait_fence;
  VkCommandBuffer cmd;
} tcontext_frame;

typedef struct _tcontext_swapchain_frame {
  VkImage image;
  VkImageView image_view;
  VkFramebuffer framebuffer;
  // Only with window_depth.
  VkImage depth;
  VmaAllocation depth_memory;
  VkImageView depth_view;
} _tcontext_swapchain_frame;

typedef struct tcontext {
  VkInstance instance;
  VkSurfaceKHR surface;
  VkPhysicalDevice ph_device;
  VkDevice device;
  VkQueue queue;
  VkSwapchainKHR old_swapchain;
  VkSwapchainKHR swapchain;
  // How the swapchain in use presents (a VkPresentModeKHR).
  int present_mode;
  VkDescriptorPool descriptor_pool;

  int fif;
  int current_frame;
  bool swapchain_ok;
  VkCommandPool cmd_pool;
  tcontext_frame* frames;
  VkSemaphore* render_completes;
  VkCommandBuffer transfer_cmd;
  VkFence transfer_fence;

  uint32_t image_count;
  uint32_t current_image;
  uint32_t min_image_count;
  _tcontext_swapchain_frame* swapchain_frames;
  VkRenderPass renderpass;
  // The same pass, but keeping what the window image already shows: it
  // continues a frame after tcontext_capture_point.
  VkRenderPass load_renderpass;
  // The window passes also have a D16 depth attachment (cleared, never stored), so that the game's scene
  // pipelines are compatible with them and the scene is drawn straight into the window. Android only, and
  // with the same color format as the scene.
  bool window_depth;

  VmaAllocator allocator;

  uint32_t queue_family;
  VkSurfaceFormatKHR surface_format;
  ivec2 size;

  // Whether the window's images may be copied from (the driver allows
  // transfer-source use), and a hook to do so: called with the frame's
  // command buffer after the window render pass has ended, while image is in
  // the present layout. It must leave the image in that layout.
  bool swapchain_readable;
  // Whether the window's images may be copied to (transfer-destination use and
  // blits into their format): what lets a frame start from a copied picture
  // (tcontext_continue) instead of a cleared one (tcontext_clear).
  bool swapchain_writable;
  void (*after_render)(struct tcontext* context, VkCommandBuffer cmd,
                       VkImage image, void* user);
  void* after_render_user;
  // The hook has already run in this frame, at tcontext_capture_point.
  bool after_render_done;
  // Seconds the last frame spent in each blocking call, for performance
  // readouts: waiting for the frame slot's earlier work on the GPU, getting a
  // window image, submitting the frame, and presenting it.
  double fence_seconds, acquire_seconds, submit_seconds, present_seconds;
} tcontext;

VkShaderModule tcontext_create_shader(tcontext* context, const char* filename);
// A required resource is missing: the program was started outside its folder.
// Tells the user and exits.
void tfatal_wrong_root(const char* missing_file);

// How VSync presents, read whenever the swapchain is (re)created: 0 the screen's queue
// (FIFO), 1 the newest finished frame at each refresh (MAILBOX), 2 the queue, but a late
// frame is shown at once (FIFO_RELAXED). Falls back to 0 where the mode is not offered.
extern int tcontext_vsync_present;
tcontext* tcontext_create(twindow* window, bool vsync, int fif);
#ifdef __ANDROID__
VkRenderPass tcontext_create_scene_pass(tcontext* context);
#endif
void tcontext_resize(tcontext* context, const ivec2 size, bool vsync);
void tcontext_replace_surface(tcontext* context, twindow* window, bool vsync);
void tcontext_wait_frame(tcontext* context);
bool tcontext_begin(tcontext* context, bool fence_waited);
void tcontext_clear(tcontext* context, const vec4 clear_color);
// Begins the window render pass like tcontext_clear, but keeps what the window
// image already holds: for a frame whose picture was copied into the image
// first. The image must be in the present layout, as that copy leaves it.
void tcontext_continue(tcontext* context);
void tcontext_end(tcontext* context);
// Runs the after_render hook now instead of at the end of the frame: what has
// been drawn so far is what it sees, and whatever is drawn after this call
// only reaches the screen. Called between tcontext_clear and tcontext_end.
void tcontext_capture_point(tcontext* context);
void tcontext_wait_idle(tcontext* context);
void tcontext_destroy(tcontext* context);

#endif
