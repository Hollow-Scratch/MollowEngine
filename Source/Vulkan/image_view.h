#ifndef HOLLOW_VULKAN_IMAGEVIEW_HEADER
#define HOLLOW_VULKAN_IMAGEVIEW_HEADER

#include "Context.h"

bool Vulkan_createImageViews(VulkanContext* ctx);
void Vulkan_DestroyImageViews(VulkanContext *ctx);

#endif