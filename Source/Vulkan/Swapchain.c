#include "Swapchain.h"
#include "../Vector.h"

#include <stdlib.h>

static VkResult chooseSurfaceFormat(
	const VulkanContext *ctx, VkSurfaceFormatKHR *format)
{
	VECTOR_AUTO formats = VECTOR_INIT(VkSurfaceFormatKHR);
	uint32_t count;
	VkResult result;
	do {
		result = vkGetPhysicalDeviceSurfaceFormatsKHR(
			ctx->physicalDevice, ctx->surface, &count, nullptr);
		if (result != VK_SUCCESS) {
			return result;
		}
		if (!count) {
			break;
		}
		if (!VECTOR_RESIZE(&formats, count)) {
			return VK_ERROR_OUT_OF_HOST_MEMORY;
		}
		result = vkGetPhysicalDeviceSurfaceFormatsKHR(
			ctx->physicalDevice, ctx->surface, &count,
			formats.data);
	} while (result == VK_INCOMPLETE);
	if (result != VK_SUCCESS) {
		return result;
	}
	if (!count) {
		return VK_ERROR_FORMAT_NOT_SUPPORTED;
	}
	const VkSurfaceFormatKHR *available = formats.data;
	*format = available[0];
	if (count == 1 && format->format == VK_FORMAT_UNDEFINED) {
		format->format = VK_FORMAT_B8G8R8A8_SRGB;
		return VK_SUCCESS;
	}
	for (uint32_t i = 0; i < count; ++i) {
		if (available[i].format == VK_FORMAT_B8G8R8A8_SRGB &&
			available[i].colorSpace ==
				VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
			*format = available[i];
			break;
		}
	}
	return VK_SUCCESS;
}

static VkResult choosePresentMode(
	const VulkanContext *ctx, VkPresentModeKHR *mode)
{
	VECTOR_AUTO modes = VECTOR_INIT(VkPresentModeKHR);
	uint32_t count;
	VkResult result;
	do {
		result = vkGetPhysicalDeviceSurfacePresentModesKHR(
			ctx->physicalDevice, ctx->surface, &count, nullptr);
		if (result != VK_SUCCESS) {
			return result;
		}
		if (!count) {
			return VK_ERROR_INITIALIZATION_FAILED;
		}
		if (!VECTOR_RESIZE(&modes, count)) {
			return VK_ERROR_OUT_OF_HOST_MEMORY;
		}
		result = vkGetPhysicalDeviceSurfacePresentModesKHR(
			ctx->physicalDevice, ctx->surface, &count, modes.data);
	} while (result == VK_INCOMPLETE);
	if (result != VK_SUCCESS) {
		return result;
	}

	const VkPresentModeKHR *available = modes.data;
	bool supportsFifo = false;
	for (uint32_t i = 0; i < count; ++i) {
		if (available[i] == VK_PRESENT_MODE_MAILBOX_KHR) {
			*mode = available[i];
			return VK_SUCCESS;
		}
		if (available[i] == VK_PRESENT_MODE_FIFO_KHR) {
			supportsFifo = true;
		}
	}
	*mode = VK_PRESENT_MODE_FIFO_KHR;
	return supportsFifo ? VK_SUCCESS : VK_ERROR_INITIALIZATION_FAILED;
}

static uint32_t clampExtent(uint32_t size, uint32_t min, uint32_t max)
{
	if (size < min) {
		return min;
	}
	return size > max ? max : size;
}

static VkResult getSwapchainImages(VkDevice device, VulkanSwapchain *swapchain)
{
	VECTOR_AUTO images = VECTOR_INIT(VkImage);
	uint32_t count;
	VkResult result;
	do {
		result = vkGetSwapchainImagesKHR(
			device, swapchain->handle, &count, nullptr);
		if (result != VK_SUCCESS) {
			return result;
		}
		if (!count) {
			break;
		}
		if (!VECTOR_RESIZE(&images, count)) {
			return VK_ERROR_OUT_OF_HOST_MEMORY;
		}
		result = vkGetSwapchainImagesKHR(
			device, swapchain->handle, &count, images.data);
	} while (result == VK_INCOMPLETE);
	if (result != VK_SUCCESS) {
		return result;
	}
	if (!count) {
		return VK_ERROR_INITIALIZATION_FAILED;
	}

	swapchain->imageCount = count;
	swapchain->images = images.data;
	images.data = nullptr;
	return VK_SUCCESS;
}

VkResult Vulkan_CreateSwapchain(
	VulkanContext *ctx, VkExtent2D framebufferExtent)
{
	if (!ctx || !ctx->physicalDevice || !ctx->device || !ctx->surface ||
		ctx->swapchain.handle ||
		ctx->queueFamilies.graphics == UINT32_MAX ||
		ctx->queueFamilies.present == UINT32_MAX) {
		return VK_ERROR_INITIALIZATION_FAILED;
	}
	if (!framebufferExtent.width || !framebufferExtent.height) {
		return VK_NOT_READY;
	}
	VkSurfaceCapabilitiesKHR caps;
	VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
		ctx->physicalDevice, ctx->surface, &caps);
	if (result != VK_SUCCESS) {
		return result;
	}
	VkExtent2D extent = caps.currentExtent;
	if (extent.width == UINT32_MAX) {
		extent.width = clampExtent(framebufferExtent.width,
			caps.minImageExtent.width, caps.maxImageExtent.width);
		extent.height = clampExtent(framebufferExtent.height,
			caps.minImageExtent.height, caps.maxImageExtent.height);
	}
	if (!extent.width || !extent.height) {
		return VK_NOT_READY;
	}
	if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) ||
		!caps.supportedCompositeAlpha) {
		return VK_ERROR_INITIALIZATION_FAILED;
	}

	VkSurfaceFormatKHR format;
	result = chooseSurfaceFormat(ctx, &format);
	if (result != VK_SUCCESS) {
		return result;
	}
	VkPresentModeKHR mode;
	result = choosePresentMode(ctx, &mode);
	if (result != VK_SUCCESS) {
		return result;
	}
	uint32_t imageCount = caps.minImageCount;
	if (imageCount < UINT32_MAX &&
		(!caps.maxImageCount || imageCount < caps.maxImageCount)) {
		++imageCount;
	}
	const uint32_t families[] = {
		ctx->queueFamilies.graphics, ctx->queueFamilies.present};
	bool separateQueues = families[0] != families[1];
	VkSwapchainCreateInfoKHR info = {
		.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
		.surface = ctx->surface,
		.minImageCount = imageCount,
		.imageFormat = format.format,
		.imageColorSpace = format.colorSpace,
		.imageExtent = extent,
		.imageArrayLayers = 1,
		.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
		.imageSharingMode = separateQueues ? VK_SHARING_MODE_CONCURRENT
						   : VK_SHARING_MODE_EXCLUSIVE,
		.queueFamilyIndexCount = separateQueues ? 2u : 0u,
		.pQueueFamilyIndices = separateQueues ? families : nullptr,
		.preTransform = caps.currentTransform,
		// The lowest supported bit prefers opaque when available.
		.compositeAlpha = caps.supportedCompositeAlpha &
			(0u - caps.supportedCompositeAlpha),
		.presentMode = mode,
		.clipped = VK_TRUE,
	};
	VulkanSwapchain swapchain = {
		.imageFormat = format.format, .extent = extent};
	result = vkCreateSwapchainKHR(
		ctx->device, &info, nullptr, &swapchain.handle);
	if (result != VK_SUCCESS) {
		return result;
	}
	result = getSwapchainImages(ctx->device, &swapchain);
	if (result != VK_SUCCESS) {
		vkDestroySwapchainKHR(ctx->device, swapchain.handle, nullptr);
		return result;
	}
	ctx->swapchain = swapchain;
	return VK_SUCCESS;
}

void Vulkan_DestroySwapchain(VulkanContext *ctx)
{
	if (!ctx) {
		return;
	}
	if (ctx->device && ctx->swapchain.handle) {
		vkDestroySwapchainKHR(
			ctx->device, ctx->swapchain.handle, nullptr);
	}
	free(ctx->swapchain.images);
	ctx->swapchain = (VulkanSwapchain){};
}
