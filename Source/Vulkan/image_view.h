#ifndef HOLLOW_VULKAN_IMAGEVIEW_HEADER
#define HOLLOW_VULKAN_IMAGEVIEW_HEADER

#include "Context.h"

VkResult Vulkan_CreateImageViews(VkDevice device, VulkanSwapchain *swapchain,
	uint32_t count, const VkImage *handles);
void Vulkan_DestroyImageViews(VkDevice device, VulkanSwapchain *swapchain);

#endif
