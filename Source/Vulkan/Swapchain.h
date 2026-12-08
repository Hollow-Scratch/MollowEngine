#ifndef HOLLOW_VULKAN_SWAPCHAIN_HEADER
#define HOLLOW_VULKAN_SWAPCHAIN_HEADER

#include "Context.h"

// VK_NOT_READY means the window has no drawable extent yet.
VkResult Vulkan_CreateSwapchain(
	VulkanContext *ctx, VkExtent2D framebufferExtent);
void Vulkan_DestroySwapchain(VulkanContext *ctx);

#endif
