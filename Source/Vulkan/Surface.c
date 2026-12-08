#include "Surface.h"
#include "../Platform.h"
#include "Debug.h"

bool createSurface(VulkanContext *ctx)
{
	if (!ctx || ctx->instance == VK_NULL_HANDLE || !window ||
		ctx->surface != VK_NULL_HANDLE) {
		return false;
	}

	VkSurfaceKHR surface = VK_NULL_HANDLE;
	if (!VULKAN_OK(glfwCreateWindowSurface(
		    ctx->instance, window, nullptr, &surface))) {
		return false;
	}
	ctx->surface = surface;
	return true;
}

void destroySurface(VulkanContext *ctx)
{
	if (ctx && ctx->instance != VK_NULL_HANDLE &&
		ctx->surface != VK_NULL_HANDLE) {
		vkDestroySurfaceKHR(ctx->instance, ctx->surface, nullptr);
		ctx->surface = VK_NULL_HANDLE;
	}
}
