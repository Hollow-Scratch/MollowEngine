#ifndef HOLLOW_VULKAN_DEVICE_HEADER
#define HOLLOW_VULKAN_DEVICE_HEADER

#include "Context.h"

#include <stdbool.h>

bool Vulkan_SelectPhysicalDevice(VulkanContext *ctx);
bool Vulkan_CreateLogicalDevice(VulkanContext *ctx);
void Vulkan_DestroyLogicalDevice(VulkanContext *ctx);

#endif
