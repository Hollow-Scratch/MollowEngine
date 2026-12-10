#include "image_view.h"

#include <stdlib.h>

VkResult Vulkan_CreateImageViews(VkDevice device, VulkanSwapchain *swapchain,
	uint32_t count, const VkImage *handles)
{
	if (!count || swapchain->images) {
		return VK_ERROR_INITIALIZATION_FAILED;
	}
	swapchain->images = calloc(count, sizeof(*swapchain->images));
	if (!swapchain->images) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}

	VkImageViewCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = swapchain->imageFormat,
		.subresourceRange =
			{
				.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
				.levelCount = 1,
				.layerCount = 1,
			},
	};
	for (uint32_t i = 0; i < count; ++i) {
		swapchain->images[i].handle = handles[i];
		swapchain->images[i].layout = VK_IMAGE_LAYOUT_UNDEFINED;
		info.image = handles[i];
		VkResult result = vkCreateImageView(
			device, &info, nullptr, &swapchain->images[i].view);
		if (result != VK_SUCCESS) {
			Vulkan_DestroyImageViews(device, swapchain);
			return result;
		}
		++swapchain->imageCount;
	}
	return VK_SUCCESS;
}

void Vulkan_DestroyImageViews(VkDevice device, VulkanSwapchain *swapchain)
{
	for (uint32_t i = 0; i < swapchain->imageCount; ++i) {
		vkDestroyImageView(device, swapchain->images[i].view, nullptr);
	}
	free(swapchain->images);
	swapchain->images = nullptr;
	swapchain->imageCount = 0;
}
