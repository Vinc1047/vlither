#include "tcontext.h"

#include <stdlib.h>
#include <string.h>

void _tcontext_create_instance(tcontext* context) {
  uint32_t instance_ext_count;
  const char** instance_ext_names =
      glfwGetRequiredInstanceExtensions(&instance_ext_count);

  // The validation layer checks every call in debug builds, where it is
  // installed (it comes with the Vulkan SDK). Asking for it on a computer
  // without it would make the instance fail.
  uint32_t validation = 0;
#ifdef TDEBUG
  {
    uint32_t layer_count = 0;
    vkEnumerateInstanceLayerProperties(&layer_count, NULL);
    VkLayerProperties* layers = layer_count ? malloc(layer_count * sizeof(*layers)) : NULL;
    if (layers && vkEnumerateInstanceLayerProperties(&layer_count, layers) >= VK_SUCCESS)
      for (uint32_t i = 0; i < layer_count; i++)
        if (!strcmp(layers[i].layerName, "VK_LAYER_KHRONOS_validation")) validation = 1;
    free(layers);
  }
#endif
  vkCreateInstance(
      &(VkInstanceCreateInfo){
          .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
          .pNext = NULL,
          .flags = 0,
          .pApplicationInfo =
              &(VkApplicationInfo){.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                                   .pNext = NULL,
                                   .pApplicationName = "app",
                                   .applicationVersion = 1,
                                   .pEngineName = "thermite",
                                   .engineVersion = 1,
                                   .apiVersion = VK_API_VERSION_1_0},
          .enabledLayerCount = validation,
          .ppEnabledLayerNames = (const char*[]){"VK_LAYER_KHRONOS_validation"},
          .enabledExtensionCount = instance_ext_count,
          .ppEnabledExtensionNames = instance_ext_names},
      NULL, &context->instance);
}

void _tcontext_create_surface(tcontext* context, twindow* window) {
  glfwCreateWindowSurface(context->instance, window->handle, NULL,
                          &context->surface);
}

int _tcontext_select_device(tcontext* context) {
  uint32_t device_count;
  vkEnumeratePhysicalDevices(context->instance, &device_count, NULL);
  VkPhysicalDevice* devices = malloc(device_count * sizeof(VkPhysicalDevice));
  typedef struct {
    int score;
    VkSurfaceFormatKHR selected_format;
    int selected_queue;
    bool supports_immediate;
    bool supports_fifo;
    bool supports_swapchain;
  } score;
  score* scores = malloc(device_count * sizeof(score));
  vkEnumeratePhysicalDevices(context->instance, &device_count, devices);

  for (int i = 0; i < device_count; i++) {
    scores[i].score = -1;
    int selected_format = -1;
    scores[i].selected_queue = -1;
    scores[i].supports_immediate = false;
    scores[i].supports_fifo = false;

    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(devices[i], &properties);
    uint32_t format_count;
    vkGetPhysicalDeviceSurfaceFormatsKHR(devices[i], context->surface,
                                         &format_count, NULL);
    VkSurfaceFormatKHR* formats =
        malloc(format_count * sizeof(VkSurfaceFormatKHR));
    vkGetPhysicalDeviceSurfaceFormatsKHR(devices[i], context->surface,
                                         &format_count, formats);

    for (int j = 0; j < format_count; j++) {
      if ((formats[j].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
           formats[j].format == VK_FORMAT_R8G8B8A8_UNORM) ||
          (formats[j].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
           formats[j].format == VK_FORMAT_B8G8R8A8_UNORM)) {
        selected_format = j;
        break;
      }
    }

    uint32_t present_mode_count;
    vkGetPhysicalDeviceSurfacePresentModesKHR(devices[i], context->surface,
                                              &present_mode_count, NULL);
    VkPresentModeKHR* present_modes =
        malloc(present_mode_count * sizeof(VkPresentModeKHR));
    vkGetPhysicalDeviceSurfacePresentModesKHR(
        devices[i], context->surface, &present_mode_count, present_modes);

    for (int j = 0; j < present_mode_count; j++) {
      if (present_modes[j] == VK_PRESENT_MODE_IMMEDIATE_KHR)
        scores[i].supports_immediate = true;
      if (present_modes[j] == VK_PRESENT_MODE_FIFO_KHR)
        scores[i].supports_fifo = true;
    }

    uint32_t queue_family_count;
    vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &queue_family_count,
                                             NULL);
    VkQueueFamilyProperties* queue_family_proprties =
        malloc(queue_family_count * sizeof(VkQueueFamilyProperties));
    vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &queue_family_count,
                                             queue_family_proprties);

    for (int j = 0; j < queue_family_count; j++) {
      VkBool32 supports_presentation;
      vkGetPhysicalDeviceSurfaceSupportKHR(devices[i], j, context->surface,
                                           &supports_presentation);

      if ((queue_family_proprties[j].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
          (queue_family_proprties[j].queueFlags & VK_QUEUE_COMPUTE_BIT) &&
          supports_presentation) {
        scores[i].selected_queue = j;
        break;
      }
    }

    free(queue_family_proprties);

    uint32_t extension_count;
    vkEnumerateDeviceExtensionProperties(devices[i], NULL, &extension_count,
                                         NULL);
    VkExtensionProperties* extensions =
        malloc(extension_count * sizeof(VkExtensionProperties));
    vkEnumerateDeviceExtensionProperties(devices[i], NULL, &extension_count,
                                         extensions);

    for (int j = 0; j < extension_count; j++) {
      if (strcmp(extensions[j].extensionName,
                 VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
        scores[i].supports_swapchain = true;
        break;
      }
    }

    free(extensions);

    // Only FIFO is sure to exist: a driver without immediate presenting (some integrated cards) still runs, with V-Sync.
    // A software renderer (CPU compatibility in the launcher) comes after any real card.
    if (selected_format != -1 && scores[i].supports_fifo &&
        scores[i].selected_queue != -1) {
      scores[i].selected_format = formats[selected_format];
      scores[i].score = 0;

      if (properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU)
        scores[i].score++;
      if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
        scores[i].score++;
      // The graphics card the player chose (the launcher passes its name on)
      // goes before any other that could do the job.
      const char* wanted = getenv("VLITHER_GPU");
      if (wanted && wanted[0] && strcmp(wanted, properties.deviceName) == 0)
        scores[i].score += 100;
    }

    free(present_modes);
    free(formats);
  }

  int selected_device = -1;
  int highest_score = -1;

  for (int i = 0; i < device_count; i++) {
    if (scores[i].score == -1) continue;

    if (scores[i].score > highest_score) {
      highest_score = scores[i].score;
      selected_device = i;
    }
  }

  if (selected_device == -1) {
    printf("No GPU found.\n");
    free(scores);
    free(devices);
    return 0;
  }

  context->queue_family = scores[selected_device].selected_queue;
  context->surface_format = scores[selected_device].selected_format;

  VkPhysicalDeviceProperties properties;
  context->ph_device = devices[selected_device];
  vkGetPhysicalDeviceProperties(context->ph_device, &properties);
  printf("GPU: %s\nMax API version: %d.%d.%d\nCurrent API version: %d.%d.%d\n",
         properties.deviceName, VK_API_VERSION_MAJOR(properties.apiVersion),
         VK_API_VERSION_MINOR(properties.apiVersion),
         VK_API_VERSION_PATCH(properties.apiVersion),
         VK_API_VERSION_MAJOR(VK_API_VERSION_1_0),
         VK_API_VERSION_MINOR(VK_API_VERSION_1_0),
         VK_API_VERSION_PATCH(VK_API_VERSION_1_0));

  free(scores);
  free(devices);
  return 1;
}

void _tcontext_create_device(tcontext* context) {
  vkCreateDevice(
      context->ph_device,
      &(VkDeviceCreateInfo){
          .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
          .pNext = NULL,
          .flags = 0,
          .queueCreateInfoCount = 1,
          .pQueueCreateInfos =
              &(VkDeviceQueueCreateInfo){
                  .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                  .pNext = NULL,
                  .flags = 0,
                  .queueFamilyIndex = context->queue_family,
                  .queueCount = 1,
                  .pQueuePriorities = &(float){1.0f}},
          .enabledLayerCount = 0,
          .ppEnabledLayerNames = NULL,
          .enabledExtensionCount = 1,
          .ppEnabledExtensionNames =
              (const char*[]){VK_KHR_SWAPCHAIN_EXTENSION_NAME}},
      NULL, &context->device);

  vkGetDeviceQueue(context->device, context->queue_family, 0, &context->queue);
}

int tcontext_vsync_present;
void _tcontext_create_swapchain(tcontext* context, bool vsync) {
  VkPresentModeKHR present = vsync ? VK_PRESENT_MODE_FIFO_KHR : VK_PRESENT_MODE_IMMEDIATE_KHR;
  context->present_mode = (int)present;
  if (vsync && tcontext_vsync_present) {
    VkPresentModeKHR wanted = tcontext_vsync_present == 1 ? VK_PRESENT_MODE_MAILBOX_KHR : VK_PRESENT_MODE_FIFO_RELAXED_KHR;
    VkPresentModeKHR offered[16];
    uint32_t count = 16;
    vkGetPhysicalDeviceSurfacePresentModesKHR(context->ph_device, context->surface, &count, offered);
    for (uint32_t i = 0; i < count; i++)
      if (offered[i] == wanted) present = wanted;
  }
  // V-Sync off on a driver that cannot present without it: FIFO, which every driver has.
  if (!vsync) {
    VkPresentModeKHR offered[16];
    uint32_t count = 16;
    bool immediate = false;
    vkGetPhysicalDeviceSurfacePresentModesKHR(context->ph_device, context->surface, &count, offered);
    for (uint32_t i = 0; i < count; i++)
      if (offered[i] == VK_PRESENT_MODE_IMMEDIATE_KHR) immediate = true;
    if (!immediate) present = VK_PRESENT_MODE_FIFO_KHR;
  }
  context->present_mode = (int)present;
  VkSurfaceCapabilitiesKHR capabilities;
  vkGetPhysicalDeviceSurfaceCapabilitiesKHR(context->ph_device,
                                            context->surface, &capabilities);

#ifdef __ANDROID__
  // The phone's picture is made at the client's own window size (apk-implementation/pc-port: a desktop-sized
  // view of the screen) and the system scales it to the surface.
  {
    extern void android_port_surface_size(int* width, int* height);
    int w = 0, h = 0;
    android_port_surface_size(&w, &h);
    if (w > 0 && h > 0) {
      if ((uint32_t)w < capabilities.minImageExtent.width) w = capabilities.minImageExtent.width;
      if ((uint32_t)h < capabilities.minImageExtent.height) h = capabilities.minImageExtent.height;
      if ((uint32_t)w > capabilities.maxImageExtent.width) w = capabilities.maxImageExtent.width;
      if ((uint32_t)h > capabilities.maxImageExtent.height) h = capabilities.maxImageExtent.height;
      capabilities.currentExtent.width = (uint32_t)w;
      capabilities.currentExtent.height = (uint32_t)h;
    }
  }
#endif
  context->size[0] = capabilities.currentExtent.width;
  context->size[1] = capabilities.currentExtent.height;
  context->min_image_count = capabilities.minImageCount + 1;
  context->swapchain_readable =
      (capabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
  VkFormatProperties format_properties;
  vkGetPhysicalDeviceFormatProperties(context->ph_device,
                                      context->surface_format.format,
                                      &format_properties);
  context->swapchain_writable =
      (capabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0 &&
      (format_properties.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) != 0;

  vkCreateSwapchainKHR(
      context->device,
      &(VkSwapchainCreateInfoKHR){
          .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
          .pNext = NULL,
          .flags = 0,
          .surface = context->surface,
          .minImageCount = context->min_image_count,
          .imageFormat = context->surface_format.format,
          .imageColorSpace = context->surface_format.colorSpace,
          .imageExtent = capabilities.currentExtent,
          .imageArrayLayers = 1,
          .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                        (context->swapchain_readable
                             ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                             : 0) |
                        (context->swapchain_writable
                             ? VK_IMAGE_USAGE_TRANSFER_DST_BIT
                             : 0),
          .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
          .queueFamilyIndexCount = 0,
          .pQueueFamilyIndices = NULL,
#ifdef __ANDROID__
          // The compositor turns the picture with the screen; the game draws it upright.
          .preTransform = (capabilities.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : capabilities.currentTransform,
#else
          .preTransform = capabilities.currentTransform,
#endif
          .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
          .presentMode = present,
          .clipped = VK_TRUE,
          .oldSwapchain = context->old_swapchain},
      NULL, &context->swapchain);
}

// load: the pass that goes on drawing over a window image already drawn to
// in this frame, instead of clearing it.
static void create_target_pass(tcontext* context, bool load, bool scene,
                               VkRenderPass* renderpass) {
  bool depth = scene || context->window_depth;
  vkCreateRenderPass(
      context->device,
      &(VkRenderPassCreateInfo){
          .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
          .pNext = NULL,
          .flags = 0,
          .attachmentCount = depth ? 2 : 1,
          .pAttachments =
              (VkAttachmentDescription[]){{
                  .flags = 0,
                  .format = context->surface_format.format,
                  .samples = VK_SAMPLE_COUNT_1_BIT,
                  .loadOp = load ? VK_ATTACHMENT_LOAD_OP_LOAD
                                 : VK_ATTACHMENT_LOAD_OP_CLEAR,
                  .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                  .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                  .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                  .initialLayout = load ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
                                        : VK_IMAGE_LAYOUT_UNDEFINED,
                  .finalLayout = scene ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                       : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR},
                  // Matches the scene pass's depth (renderer.c). Nothing drawn after a continue uses it.
                  {.format = VK_FORMAT_D16_UNORM,
                   .samples = VK_SAMPLE_COUNT_1_BIT,
                   .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                   .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                   .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                   .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                   .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                   .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}},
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
                  .pResolveAttachments = NULL,
                  .pDepthStencilAttachment =
                      depth
                          ? &(VkAttachmentReference){
                                .attachment = 1,
                                .layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}
                          : NULL,
                  .preserveAttachmentCount = 0,
                  .pPreserveAttachments = NULL},
          .dependencyCount = context->window_depth ? 3 : 2,
          .pDependencies =
              (VkSubpassDependency[]){
                  {.srcSubpass = VK_SUBPASS_EXTERNAL,
                   .dstSubpass = 0,
                   .srcStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                   VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                   .dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                   VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                   .srcAccessMask =
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                   .dstAccessMask =
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
                   .dependencyFlags = 0},
                  {.srcSubpass = VK_SUBPASS_EXTERNAL,
                   .dstSubpass = 0,
                   .srcStageMask =
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                   .dstStageMask =
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                   .srcAccessMask = 0,
                   .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
                   .dependencyFlags = 0},
                  // Keep the Android passes compatible and make the off-screen color visible to ImGui.
                  {.srcSubpass = 0,
                   .dstSubpass = VK_SUBPASS_EXTERNAL,
                   .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                   .dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                   .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                   .dstAccessMask = VK_ACCESS_SHADER_READ_BIT}}},
      NULL, renderpass);
}

#ifdef __ANDROID__
VkRenderPass tcontext_create_scene_pass(tcontext* context) {
  VkRenderPass pass;
  create_target_pass(context, false, true, &pass);
  return pass;
}
#endif

void _tcontext_create_views(tcontext* context) {
  vkGetSwapchainImagesKHR(context->device, context->swapchain,
                          &context->image_count, NULL);
  context->swapchain_frames =
      malloc(context->image_count * sizeof(_tcontext_swapchain_frame));

  VkImage* images = malloc(context->image_count * sizeof(VkImage));
  vkGetSwapchainImagesKHR(context->device, context->swapchain,
                          &context->image_count, images);

  for (int i = 0; i < context->image_count; i++)
    context->swapchain_frames[i].image = images[i];

  free(images);

  for (int i = 0; i < context->image_count; i++) {
    vkCreateImageView(
        context->device,
        &(VkImageViewCreateInfo){
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .pNext = NULL,
            .flags = 0,
            .image = context->swapchain_frames[i].image,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = context->surface_format.format,
            .components =
                (VkComponentMapping){.r = VK_COMPONENT_SWIZZLE_IDENTITY,
                                     .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                                     .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                                     .a = VK_COMPONENT_SWIZZLE_IDENTITY},
            .subresourceRange =
                (VkImageSubresourceRange){
                    .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                    .baseMipLevel = 0,
                    .levelCount = 1,
                    .baseArrayLayer = 0,
                    .layerCount = 1}},
        NULL, &context->swapchain_frames[i].image_view);

    _tcontext_swapchain_frame* sf = &context->swapchain_frames[i];
    if (context->window_depth) {
      // Transient: on a tiled (phone) GPU it lives in tile memory only, when the driver offers lazy memory.
      VkImageCreateInfo depth_info = {
          .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
          .imageType = VK_IMAGE_TYPE_2D,
          .format = VK_FORMAT_D16_UNORM,
          .extent = {.width = context->size[0], .height = context->size[1], .depth = 1},
          .mipLevels = 1,
          .arrayLayers = 1,
          .samples = VK_SAMPLE_COUNT_1_BIT,
          .tiling = VK_IMAGE_TILING_OPTIMAL,
          .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,
          .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
          .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
      if (vmaCreateImage(context->allocator, &depth_info,
                         &(VmaAllocationCreateInfo){.usage = VMA_MEMORY_USAGE_GPU_LAZILY_ALLOCATED},
                         &sf->depth, &sf->depth_memory, NULL) != VK_SUCCESS)
        vmaCreateImage(context->allocator, &depth_info,
                       &(VmaAllocationCreateInfo){.usage = VMA_MEMORY_USAGE_AUTO},
                       &sf->depth, &sf->depth_memory, NULL);
      vkCreateImageView(
          context->device,
          &(VkImageViewCreateInfo){
              .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
              .image = sf->depth,
              .viewType = VK_IMAGE_VIEW_TYPE_2D,
              .format = VK_FORMAT_D16_UNORM,
              .subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
                                   .levelCount = 1,
                                   .layerCount = 1}},
          NULL, &sf->depth_view);
    }
    vkCreateFramebuffer(
        context->device,
        &(VkFramebufferCreateInfo){
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .pNext = NULL,
            .flags = 0,
            .renderPass = context->renderpass,
            .attachmentCount = context->window_depth ? 2 : 1,
            .pAttachments = (VkImageView[]){sf->image_view, sf->depth_view},
            .width = context->size[0],
            .height = context->size[1],
            .layers = 1},
        NULL, &context->swapchain_frames[i].framebuffer);
  }
}

void _tcontext_create_frames(tcontext* context) {
  context->frames = malloc(context->fif * sizeof(tcontext_frame));
  context->render_completes =
      malloc(context->image_count * sizeof(VkSemaphore));

  for (int i = 0; i < context->fif; i++) {
    vkCreateSemaphore(context->device,
                      &(VkSemaphoreCreateInfo){
                          .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
                          .pNext = NULL,
                          .flags = 0},
                      NULL, &context->frames[i].present_complete);
    vkCreateFence(
        context->device,
        &(VkFenceCreateInfo){.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                             .pNext = NULL,
                             .flags = VK_FENCE_CREATE_SIGNALED_BIT},
        NULL, &context->frames[i].wait_fence);
  }

  for (int i = 0; i < context->image_count; i++) {
    vkCreateSemaphore(context->device,
                      &(VkSemaphoreCreateInfo){
                          .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
                          .pNext = NULL,
                          .flags = 0},
                      NULL, &context->render_completes[i]);
  }

  vkCreateCommandPool(
      context->device,
      &(VkCommandPoolCreateInfo){
          .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
          .pNext = NULL,
          .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
          .queueFamilyIndex = context->queue_family},
      NULL, &context->cmd_pool);

  VkCommandBuffer* cmd_buffers =
      malloc((context->fif + 1) * sizeof(VkCommandBuffer));
  vkAllocateCommandBuffers(
      context->device,
      &(VkCommandBufferAllocateInfo){
          .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
          .pNext = NULL,
          .commandPool = context->cmd_pool,
          .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
          .commandBufferCount = context->fif + 1},
      cmd_buffers);

  for (int i = 0; i < context->fif; i++)
    context->frames[i].cmd = cmd_buffers[i];

  context->transfer_cmd = cmd_buffers[context->fif];

  free(cmd_buffers);

  vkCreateFence(
      context->device,
      &(VkFenceCreateInfo){.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                           .pNext = NULL,
                           .flags = 0},
      NULL, &context->transfer_fence);
}

void _tcontext_create_allocator(tcontext* context) {
  vmaCreateAllocator(
      &(VmaAllocatorCreateInfo){.flags = 0,
                                .physicalDevice = context->ph_device,
                                .device = context->device,
                                .instance = context->instance,
                                .vulkanApiVersion = VK_API_VERSION_1_0},
      &context->allocator);
}

#ifdef _WIN32
__declspec(dllimport) int __stdcall MessageBoxA(void* window, const char* text,
                                                const char* caption, unsigned type);
#endif
void tfatal_wrong_root(const char* missing_file) {
  printf("error reading file: \'%s\'\n", missing_file);
#ifdef _WIN32
  MessageBoxA(NULL, "Wrong app Root, check your working directory!", "Vlither", 0x10);
#else
  fprintf(stderr, "Wrong app Root, check your working directory!\n");
#endif
  exit(1);
}

VkShaderModule tcontext_create_shader(tcontext* context, const char* filename) {
  FILE* file = fopen(filename, "rb");
  if (!file) tfatal_wrong_root(filename);

  fseek(file, 0, SEEK_END);
  long file_size = ftell(file);
  rewind(file);

  unsigned int* content = malloc(file_size);
  fread(content, sizeof(unsigned int), file_size / sizeof(unsigned int), file);
  fclose(file);

  VkShaderModule module;
  vkCreateShaderModule(context->device,
                       &(VkShaderModuleCreateInfo){
                           .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                           .pNext = NULL,
                           .flags = 0,
                           .codeSize = file_size,
                           .pCode = content,
                       },
                       NULL, &module);
  free(content);
  return module;
}

void _tcontext_create_descriptor_pool(tcontext* context) {
  vkCreateDescriptorPool(
      context->device,
      &(VkDescriptorPoolCreateInfo){
          .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
          .pNext = NULL,
          .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
          .maxSets = 256,
          .poolSizeCount = 2,
          .pPoolSizes =
              (VkDescriptorPoolSize[]){
                  {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 256},
                  {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 256},
              }},
      NULL, &context->descriptor_pool);
}

static void _tcontext_destroy_views(tcontext* context) {
  for (int i = 0; i < context->image_count; i++) {
    _tcontext_swapchain_frame* sf = &context->swapchain_frames[i];
    vkDestroyFramebuffer(context->device, sf->framebuffer, NULL);
    vkDestroyImageView(context->device, sf->image_view, NULL);
    if (context->window_depth) {
      vkDestroyImageView(context->device, sf->depth_view, NULL);
      vmaDestroyImage(context->allocator, sf->depth, sf->depth_memory);
    }
  }
  free(context->swapchain_frames);
}

tcontext* tcontext_create(twindow* window, bool vsync, int fif) {
  tcontext* context = malloc(sizeof(tcontext));
  context->after_render = NULL;
  context->after_render_user = NULL;
  context->after_render_done = false;
  context->swapchain_readable = false;
  context->swapchain_writable = false;
  context->fif = fif;
  context->old_swapchain = VK_NULL_HANDLE;
  context->swapchain_ok = true;
  context->current_frame = 0;

  _tcontext_create_instance(context);
  _tcontext_create_surface(context, window);
  if (!_tcontext_select_device(context)) {
    return NULL;
  }
  _tcontext_create_device(context);
  _tcontext_create_swapchain(context, vsync);
#ifdef __ANDROID__
  context->window_depth = true;
#else
  context->window_depth = false;
#endif
  create_target_pass(context, false, false, &context->renderpass);
  create_target_pass(context, true, false, &context->load_renderpass);
  // The views may need the allocator (window_depth).
  _tcontext_create_allocator(context);
  _tcontext_create_views(context);
  _tcontext_create_frames(context);
  _tcontext_create_descriptor_pool(context);
  return context;
}

void tcontext_resize(tcontext* context, const ivec2 size, bool vsync) {
  tcontext_wait_idle(context);
  context->old_swapchain = context->swapchain;

  _tcontext_destroy_views(context);

  _tcontext_create_swapchain(context, vsync);
  vkDestroySwapchainKHR(context->device, context->old_swapchain, NULL);
  _tcontext_create_views(context);

  context->swapchain_ok = true;
}

// A new window surface for the same device (Android: the app's surface is destroyed whenever it goes to the
// background, and a new one is made when it comes back). The swapchain is made again on it.
void tcontext_replace_surface(tcontext* context, twindow* window, bool vsync) {
  tcontext_wait_idle(context);
  _tcontext_destroy_views(context);
  vkDestroySwapchainKHR(context->device, context->swapchain, NULL);
  vkDestroySurfaceKHR(context->instance, context->surface, NULL);
  _tcontext_create_surface(context, window);
  context->old_swapchain = VK_NULL_HANDLE;
  _tcontext_create_swapchain(context, vsync);
  _tcontext_create_views(context);
  context->swapchain_ok = true;
}

void tcontext_wait_frame(tcontext* context) {
  tcontext_frame* fr = context->frames + context->current_frame;
  double begun = glfwGetTime();
  vkWaitForFences(context->device, 1, &fr->wait_fence, VK_TRUE, UINT64_MAX);
  context->fence_seconds = glfwGetTime() - begun;
}

bool tcontext_begin(tcontext* context, bool fence_waited) {
  tcontext_frame* fr = context->frames + context->current_frame;
  if (!fence_waited) tcontext_wait_frame(context);
  double fenced = glfwGetTime();
  // old render method: the fence was reset here, before the image was
  // acquired. When acquiring failed nothing was submitted to signal it again,
  // and the next frame waited on it for ever (a freeze on some resizes and
  // fullscreen switches).
  // vkResetFences(context->device, 1, &fr->wait_fence);

  VkResult r = vkAcquireNextImageKHR(context->device, context->swapchain,
                                     UINT64_MAX, fr->present_complete,
                                     VK_NULL_HANDLE, &context->current_image);
  context->acquire_seconds = glfwGetTime() - fenced;

  // old render method: only VK_ERROR_OUT_OF_DATE_KHR was handled.
  // if (r == VK_ERROR_OUT_OF_DATE_KHR) {
  if (r < 0) {
    context->swapchain_ok = false;
    return false;
  }
  // Reset only now that a frame will be submitted to signal it.
  vkResetFences(context->device, 1, &fr->wait_fence);

  vkResetCommandBuffer(fr->cmd, 0);
  vkBeginCommandBuffer(fr->cmd,
                       &(VkCommandBufferBeginInfo){
                           .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                           .pNext = NULL,
                           .flags = 0,
                           .pInheritanceInfo = NULL});

  return true;
}

void tcontext_clear(tcontext* context, const vec4 clear_color) {
  tcontext_frame* fr = context->frames + context->current_frame;
  _tcontext_swapchain_frame* sfr =
      context->swapchain_frames + context->current_image;

  vkCmdBeginRenderPass(
      fr->cmd,
      &(VkRenderPassBeginInfo){
          .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
          .pNext = NULL,
          .renderPass = context->renderpass,
          .framebuffer = sfr->framebuffer,
          .renderArea = {.offset = {.x = 0, .y = 0},
                         .extent = {.width = context->size[0],
                                    .height = context->size[1]}},
          .clearValueCount = context->window_depth ? 2 : 1,
          .pClearValues =
              (VkClearValue[]){
                  {.color = {.float32 = {clear_color[0], clear_color[1],
                                         clear_color[2], clear_color[3]}}},
                  {.depthStencil = {1.0f, 0}}}},
      VK_SUBPASS_CONTENTS_INLINE);
}

void tcontext_continue(tcontext* context) {
  tcontext_frame* fr = context->frames + context->current_frame;
  _tcontext_swapchain_frame* sfr =
      context->swapchain_frames + context->current_image;

  vkCmdBeginRenderPass(
      fr->cmd,
      &(VkRenderPassBeginInfo){
          .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
          .pNext = NULL,
          .renderPass = context->load_renderpass,
          .framebuffer = sfr->framebuffer,
          .renderArea = {.offset = {.x = 0, .y = 0},
                         .extent = {.width = context->size[0],
                                    .height = context->size[1]}},
          .clearValueCount = context->window_depth ? 2 : 0,
          .pClearValues = context->window_depth ? (VkClearValue[]){{.color = {.float32 = {0}}}, {.depthStencil = {1.0f, 0}}} : NULL},
      VK_SUBPASS_CONTENTS_INLINE);
}

void tcontext_capture_point(tcontext* context) {
  if (!context->after_render || context->after_render_done) return;
  tcontext_frame* fr = context->frames + context->current_frame;
  _tcontext_swapchain_frame* sfr =
      context->swapchain_frames + context->current_image;

  // The window pass ends here for the hook, as it would at the end of the
  // frame, and a second one takes the frame up again where it stopped.
  vkCmdEndRenderPass(fr->cmd);
  context->after_render(context, fr->cmd, sfr->image,
                        context->after_render_user);
  context->after_render_done = true;
  vkCmdBeginRenderPass(
      fr->cmd,
      &(VkRenderPassBeginInfo){
          .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
          .pNext = NULL,
          .renderPass = context->load_renderpass,
          .framebuffer = sfr->framebuffer,
          .renderArea = {.offset = {.x = 0, .y = 0},
                         .extent = {.width = context->size[0],
                                    .height = context->size[1]}},
          .clearValueCount = context->window_depth ? 2 : 0,
          .pClearValues = context->window_depth ? (VkClearValue[]){{.color = {.float32 = {0}}}, {.depthStencil = {1.0f, 0}}} : NULL},
      VK_SUBPASS_CONTENTS_INLINE);
}

void tcontext_end(tcontext* context) {
  tcontext_frame* fr = context->frames + context->current_frame;

  vkCmdEndRenderPass(fr->cmd);
  if (context->after_render && !context->after_render_done)
    context->after_render(
        context, fr->cmd,
        context->swapchain_frames[context->current_image].image,
        context->after_render_user);
  context->after_render_done = false;
  vkEndCommandBuffer(fr->cmd);

  double ended = glfwGetTime();
  vkQueueSubmit(
      context->queue, 1,
      &(VkSubmitInfo){.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                      .pNext = NULL,
                      .waitSemaphoreCount = 1,
                      .pWaitSemaphores = &fr->present_complete,
                      .pWaitDstStageMask =
                          &(VkPipelineStageFlags){
                              VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT},
                      .commandBufferCount = 1,
                      .pCommandBuffers = &fr->cmd,
                      .signalSemaphoreCount = 1,
                      .pSignalSemaphores =
                          &context->render_completes[context->current_image]},
      fr->wait_fence);
  double submitted = glfwGetTime();
  context->submit_seconds = submitted - ended;

  VkResult r = vkQueuePresentKHR(
      context->queue,
      &(VkPresentInfoKHR){
          .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
          .pNext = NULL,
          .waitSemaphoreCount = 1,
          .pWaitSemaphores = &context->render_completes[context->current_image],
          .swapchainCount = 1,
          .pSwapchains = &context->swapchain,
          .pImageIndices = &context->current_image,
          .pResults = NULL});

  context->present_seconds = glfwGetTime() - submitted;
  if (r == VK_ERROR_OUT_OF_DATE_KHR) {
    context->swapchain_ok = false;
  }

  context->current_frame = (context->current_frame + 1) % context->fif;
}

void tcontext_wait_idle(tcontext* context) { vkQueueWaitIdle(context->queue); }

void tcontext_destroy(tcontext* context) {
  vkDestroyDescriptorPool(context->device, context->descriptor_pool, NULL);
  _tcontext_destroy_views(context); // its depth images come from the allocator
  vmaDestroyAllocator(context->allocator);

  vkDestroyFence(context->device, context->transfer_fence, NULL);
  vkDestroyCommandPool(context->device, context->cmd_pool, NULL);

  for (int i = 0; i < context->image_count; i++) {
    vkDestroySemaphore(context->device, context->render_completes[i], NULL);
  }

  for (int i = 0; i < context->fif; i++) {
    vkDestroyFence(context->device, context->frames[i].wait_fence, NULL);
    vkDestroySemaphore(context->device, context->frames[i].present_complete,
                       NULL);
  }

  free(context->render_completes);
  free(context->frames);

  vkDestroyRenderPass(context->device, context->renderpass, NULL);
  vkDestroyRenderPass(context->device, context->load_renderpass, NULL);
  vkDestroySwapchainKHR(context->device, context->swapchain, NULL);
  vkDestroyDevice(context->device, NULL);
  vkDestroySurfaceKHR(context->instance, context->surface, NULL);
  vkDestroyInstance(context->instance, NULL);

  free(context);
}
