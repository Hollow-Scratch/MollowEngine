#include "Vulkan.h"
#include "../Platform.h"
#include "Context.h"
#include "Device.h"
#include "Instance.h"
#include "Renderer.h"
#include "Surface.h"

static VulkanContext vulkanContext;
static VulkanContext *const ctx = &vulkanContext;
static VulkanRenderer renderer;

bool Vulkan_Init(void)
{
	if (ctx->instance) {
		return false;
	}
	if (!Vulkan_CreateInstance(ctx) || !createSurface(ctx) ||
		!Vulkan_SelectPhysicalDevice(ctx) ||
		!Vulkan_CreateLogicalDevice(ctx) ||
		!Vulkan_InitRenderer(ctx, &renderer)) {
		Vulkan_Shutdown();
		return false;
	}
	return true;
}

bool Vulkan_Draw(void)
{
	int width, height;
	Platform_GetFramebufferSize(&width, &height);
	VkExtent2D extent = {
		.width = width > 0 ? (uint32_t)width : 0,
		.height = height > 0 ? (uint32_t)height : 0,
	};
	bool success = Vulkan_DrawFrame(
		ctx, &renderer, extent, Platform_ConsumeFramebufferResize());
	if (success && renderer.swapchainDirty && !WindowShouldClose()) {
		Platform_WaitEvents();
	}
	return success;
}

void Vulkan_Shutdown(void)
{
	if (ctx->device) {
		if (!Vulkan_DestroyRenderer(ctx, &renderer)) {
			return;
		}
		Vulkan_DestroyLogicalDevice(ctx);
	}
	destroySurface(ctx);
	Vulkan_DestroyInstance(ctx);
	*ctx = (VulkanContext){};
}
