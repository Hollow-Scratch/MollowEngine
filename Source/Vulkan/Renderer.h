#ifndef HOLLOW_VULKAN_RENDERER_HEADER
#define HOLLOW_VULKAN_RENDERER_HEADER

#include "Buffer.h"
#include "Pipeline.h"

#define VULKAN_FRAMES_IN_FLIGHT 2

typedef struct VulkanFrame {
	VkCommandBuffer commands;
	VkFence fence;
	VkSemaphore imageAvailable;
	bool acquisitionPending;
} VulkanFrame;

typedef struct VulkanRenderer {
	VulkanPipeline pipeline;
	VkCommandPool commandPool;
	VulkanMemoryAllocator memory;
	VulkanBuffer vertices;
	VulkanBuffer indices;
	VulkanBufferUpload upload;
	VulkanFrame frames[VULKAN_FRAMES_IN_FLIGHT];
	uint32_t frameIndex;
	bool swapchainDirty;
} VulkanRenderer;

// Initialize a zeroed renderer. A failed draw is fatal; destroy before reuse.
bool Vulkan_InitRenderer(VulkanContext *ctx, VulkanRenderer *renderer);
bool Vulkan_DrawFrame(VulkanContext *ctx, VulkanRenderer *renderer,
	VkExtent2D framebufferExtent, bool resized);
// Waits for outstanding work and also destroys the context's swapchain.
// Returns false and retains ownership if outstanding work cannot be waited on.
bool Vulkan_DestroyRenderer(VulkanContext *ctx, VulkanRenderer *renderer);

#endif
