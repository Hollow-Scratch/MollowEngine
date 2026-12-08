#ifndef HOLLOW_VULKAN_INSTANCE_HEADER
#define HOLLOW_VULKAN_INSTANCE_HEADER

#include "Context.h"

#include <stdbool.h>

bool Vulkan_CreateInstance(VulkanContext *ctx);
void Vulkan_DestroyInstance(VulkanContext *ctx);

#endif
