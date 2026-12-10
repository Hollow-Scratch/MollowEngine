#ifndef HOLLOW_VULKAN_COMMAND_HEADER
#define HOLLOW_VULKAN_COMMAND_HEADER

#include "Context.h"

// Create requires a null output handle. Pools belong to the graphics queue
// family; the caller owns them and must finish all submitted work before
// resetting or destroying them.
bool Vulkan_CreateCommandPool(VulkanContext *ctx,
	VkCommandPoolCreateFlags flags, VkCommandPool *pool);
bool Vulkan_ResetCommandPool(VulkanContext *ctx, VkCommandPool pool);
void Vulkan_DestroyCommandPool(VulkanContext *ctx, VkCommandPool *pool);

// Allocate primary buffers into an array that does not own existing buffers.
// Free/reset only buffers that are no longer pending. Destroying their pool
// also frees all its buffers; explicit freeing is optional. Individual buffer
// reset requires a pool created with RESET_COMMAND_BUFFER_BIT.
bool Vulkan_AllocateCommandBuffers(VulkanContext *ctx, VkCommandPool pool,
	uint32_t count, VkCommandBuffer *commands);
bool Vulkan_ResetCommandBuffer(VkCommandBuffer commands);
void Vulkan_FreeCommandBuffers(VulkanContext *ctx, VkCommandPool pool,
	uint32_t count, VkCommandBuffer *commands);

typedef struct VulkanSingleTimeCommands {
	VkCommandPool pool;
	VkCommandBuffer buffer;
	VkFence fence;
	bool submitted;
} VulkanSingleTimeCommands;

// Begin with a zeroed object and a borrowed graphics command pool. Record
// uploads and their barriers into buffer, then End submits with Submit2 and
// waits for its fence before freeing the buffer and fence. Destroy can also
// discard recording without submitting. Neither function destroys the pool.
// On a wait error, resources remain owned here unless the device is lost:
// keep the pool and referenced resources alive and retry Destroy, not End.
// The caller must serialize host access to the pool and graphics queue.
bool Vulkan_BeginSingleTimeCommands(VulkanContext *ctx, VkCommandPool pool,
	VulkanSingleTimeCommands *commands);
bool Vulkan_EndSingleTimeCommands(
	VulkanContext *ctx, VulkanSingleTimeCommands *commands);
bool Vulkan_DestroySingleTimeCommands(
	VulkanContext *ctx, VulkanSingleTimeCommands *commands);

#endif
