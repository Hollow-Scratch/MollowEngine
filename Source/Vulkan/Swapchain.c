#include "Swapchain.h"
#include "../Vector.h"
#include "image_view.h"

#include <stdlib.h>

static VkResult chooseSurfaceFormat(
	const VulkanContext *ctx, VkSurfaceFormatKHR *format)
{
	vector formats = VECTOR_INIT(VkSurfaceFormatKHR);
	uint32_t count;
	VkResult result;
	do {
		result = vkGetPhysicalDeviceSurfaceFormatsKHR(
			ctx->physicalDevice, ctx->surface, &count, nullptr);
		if (result != VK_SUCCESS || !count) {
			break;
		}
		if (!vector_resize(&formats, count)) {
			result = VK_ERROR_OUT_OF_HOST_MEMORY;
			break;
		}
		result = vkGetPhysicalDeviceSurfaceFormatsKHR(
			ctx->physicalDevice, ctx->surface, &count,
			formats.data);
	} while (result == VK_INCOMPLETE);
	if (result != VK_SUCCESS || !count) {
		vector_free(&formats);
		return result == VK_SUCCESS ? VK_ERROR_FORMAT_NOT_SUPPORTED
					    : result;
	}
	const VkSurfaceFormatKHR *available = formats.data;
	*format = available[0];
	for (uint32_t i = 0; i < count; ++i) {
		if (available[i].format == VK_FORMAT_B8G8R8A8_SRGB &&
			available[i].colorSpace ==
				VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
			*format = available[i];
			break;
		}
	}
	if (count == 1 && format->format == VK_FORMAT_UNDEFINED) {
		format->format = VK_FORMAT_B8G8R8A8_SRGB;
	}
	vector_free(&formats);
	return VK_SUCCESS;
}

static VkResult choosePresentMode(
	const VulkanContext *ctx, VkPresentModeKHR *mode)
{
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
		VkPresentModeKHR *modes = calloc(count, sizeof(*modes));
		if (!modes) {
			return VK_ERROR_OUT_OF_HOST_MEMORY;
		}
		result = vkGetPhysicalDeviceSurfacePresentModesKHR(
			ctx->physicalDevice, ctx->surface, &count, modes);
		if (result == VK_SUCCESS) {
			result = VK_ERROR_INITIALIZATION_FAILED;
			for (uint32_t i = 0; i < count; ++i) {
				if (modes[i] == VK_PRESENT_MODE_MAILBOX_KHR) {
					*mode = modes[i];
					result = VK_SUCCESS;
					break;
				}
				if (modes[i] == VK_PRESENT_MODE_FIFO_KHR) {
					*mode = modes[i];
					result = VK_SUCCESS;
				}
			}
		}
		free(modes);
	} while (result == VK_INCOMPLETE);
	return result;
}

static uint32_t clampExtent(uint32_t size, uint32_t min, uint32_t max)
{
	if (size < min) {
		return min;
	}
	return size > max ? max : size;
}

static VkResult createSwapchainImages(
	VkDevice device, VulkanSwapchain *swapchain)
{
	uint32_t count;
	VkResult result;
	do {
		result = vkGetSwapchainImagesKHR(
			device, swapchain->handle, &count, nullptr);
		if (result != VK_SUCCESS) {
			return result;
		}
		if (!count) {
			return VK_ERROR_INITIALIZATION_FAILED;
		}
		VkImage *handles = calloc(count, sizeof(*handles));
		if (!handles) {
			return VK_ERROR_OUT_OF_HOST_MEMORY;
		}
		result = vkGetSwapchainImagesKHR(
			device, swapchain->handle, &count, handles);
		if (result == VK_SUCCESS) {
			result = Vulkan_CreateImageViews(
				device, swapchain, count, handles);
		}
		free(handles);
	} while (result == VK_INCOMPLETE);
	return result;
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
	VkSwapchainKHR handle;
	result = vkCreateSwapchainKHR(ctx->device, &info, nullptr, &handle);
	if (result != VK_SUCCESS) {
		return result;
	}
	ctx->swapchain = (VulkanSwapchain){.handle = handle,
		.imageFormat = format.format,
		.extent = extent};
	result = createSwapchainImages(ctx->device, &ctx->swapchain);
	if (result == VK_SUCCESS) {
		VkSemaphoreCreateInfo semaphore = {
			.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
		};
		for (uint32_t i = 0; i < ctx->swapchain.imageCount; ++i) {
			VkSemaphore renderFinished = VK_NULL_HANDLE;
			result = vkCreateSemaphore(ctx->device, &semaphore,
				nullptr, &renderFinished);
			if (result != VK_SUCCESS) {
				break;
			}
			ctx->swapchain.images[i].renderFinished =
				renderFinished;
		}
	}
	if (result != VK_SUCCESS) {
		Vulkan_DestroySwapchain(ctx);
	}
	return result;
}

void Vulkan_DestroySwapchain(VulkanContext *ctx)
{
	if (!ctx || !ctx->swapchain.handle) {
		return;
	}
	for (uint32_t i = 0; i < ctx->swapchain.imageCount; ++i) {
		VulkanSwapchainImage *image = &ctx->swapchain.images[i];
		vkDestroySemaphore(ctx->device, image->renderFinished, nullptr);
	}
	Vulkan_DestroyImageViews(ctx->device, &ctx->swapchain);
	vkDestroySwapchainKHR(ctx->device, ctx->swapchain.handle, nullptr);
	ctx->swapchain = (VulkanSwapchain){};
}
