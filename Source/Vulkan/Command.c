#include "Command.h"
#include "Debug.h"

bool Vulkan_CreateCommandPool(
	VulkanContext *ctx, VkCommandPoolCreateFlags flags, VkCommandPool *pool)
{
	if (!ctx || !ctx->device || !pool || *pool ||
		ctx->queueFamilies.graphics == UINT32_MAX) {
		return false;
	}
	VkCommandPoolCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.flags = flags,
		.queueFamilyIndex = ctx->queueFamilies.graphics,
	};
	if (!VULKAN_OK(
		    vkCreateCommandPool(ctx->device, &info, nullptr, pool))) {
		*pool = VK_NULL_HANDLE;
		return false;
	}
	return true;
}

bool Vulkan_ResetCommandPool(VulkanContext *ctx, VkCommandPool pool)
{
	return VULKAN_OK(vkResetCommandPool(ctx->device, pool, 0));
}

void Vulkan_DestroyCommandPool(VulkanContext *ctx, VkCommandPool *pool)
{
	if (!ctx || !ctx->device || !pool) {
		return;
	}
	vkDestroyCommandPool(ctx->device, *pool, nullptr);
	*pool = VK_NULL_HANDLE;
}

bool Vulkan_AllocateCommandBuffers(VulkanContext *ctx, VkCommandPool pool,
	uint32_t count, VkCommandBuffer *commands)
{
	if (!ctx || !ctx->device || !pool || !count || !commands) {
		return false;
	}
	VkCommandBufferAllocateInfo info = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = pool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = count,
	};
	if (!VULKAN_OK(
		    vkAllocateCommandBuffers(ctx->device, &info, commands))) {
		// Vulkan frees any partial allocation on failure.
		for (uint32_t i = 0; i < count; ++i) {
			commands[i] = VK_NULL_HANDLE;
		}
		return false;
	}
	return true;
}

bool Vulkan_ResetCommandBuffer(VkCommandBuffer commands)
{
	return VULKAN_OK(vkResetCommandBuffer(commands, 0));
}

void Vulkan_FreeCommandBuffers(VulkanContext *ctx, VkCommandPool pool,
	uint32_t count, VkCommandBuffer *commands)
{
	if (!ctx || !ctx->device || !pool || !count || !commands) {
		return;
	}
	vkFreeCommandBuffers(ctx->device, pool, count, commands);
	for (uint32_t i = 0; i < count; ++i) {
		commands[i] = VK_NULL_HANDLE;
	}
}

bool Vulkan_BeginSingleTimeCommands(VulkanContext *ctx, VkCommandPool pool,
	VulkanSingleTimeCommands *commands)
{
	if (!ctx || !ctx->device || !pool || !commands || commands->pool ||
		commands->buffer || commands->fence || commands->submitted) {
		return false;
	}
	commands->pool = pool;
	if (!Vulkan_AllocateCommandBuffers(ctx, pool, 1, &commands->buffer)) {
		goto fail;
	}
	VkCommandBufferBeginInfo begin = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
	};
	if (!VULKAN_OK(vkBeginCommandBuffer(commands->buffer, &begin))) {
		goto fail;
	}
	return true;

fail:
	Vulkan_DestroySingleTimeCommands(ctx, commands);
	return false;
}

bool Vulkan_EndSingleTimeCommands(
	VulkanContext *ctx, VulkanSingleTimeCommands *commands)
{
	if (!ctx || !ctx->device || !ctx->graphicsQueue || !commands ||
		!commands->buffer || commands->submitted) {
		return false;
	}
	if (!VULKAN_OK(vkEndCommandBuffer(commands->buffer))) {
		goto fail;
	}
	VkFenceCreateInfo fence = {
		.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
	};
	if (!VULKAN_OK(vkCreateFence(
		    ctx->device, &fence, nullptr, &commands->fence))) {
		commands->fence = VK_NULL_HANDLE;
		goto fail;
	}
	VkCommandBufferSubmitInfo buffer = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
		.commandBuffer = commands->buffer,
	};
	VkSubmitInfo2 submit = {
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
		.commandBufferInfoCount = 1,
		.pCommandBufferInfos = &buffer,
	};
	if (!VULKAN_OK(vkQueueSubmit2(
		    ctx->graphicsQueue, 1, &submit, commands->fence))) {
		goto fail;
	}
	commands->submitted = true;
	return Vulkan_DestroySingleTimeCommands(ctx, commands);

fail:
	Vulkan_DestroySingleTimeCommands(ctx, commands);
	return false;
}

bool Vulkan_DestroySingleTimeCommands(
	VulkanContext *ctx, VulkanSingleTimeCommands *commands)
{
	if (!ctx || !ctx->device || !commands) {
		return false;
	}
	bool success = true;
	if (commands->submitted) {
		VkResult result = vkWaitForFences(
			ctx->device, 1, &commands->fence, VK_TRUE, UINT64_MAX);
		success = Vulkan_ResultSucceeded(result, "vkWaitForFences");
		if (!success && result != VK_ERROR_DEVICE_LOST) {
			// The buffer and fence may still be in use; retain
			// ownership.
			return false;
		}
	}
	vkDestroyFence(ctx->device, commands->fence, nullptr);
	if (commands->buffer) {
		Vulkan_FreeCommandBuffers(
			ctx, commands->pool, 1, &commands->buffer);
	}
	*commands = (VulkanSingleTimeCommands){};
	return success;
}
