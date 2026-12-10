#include "Buffer.h"
#include "Debug.h"

bool Vulkan_CreateBuffer(VulkanMemoryAllocator *allocator, VkDeviceSize size,
	VkBufferUsageFlags usage, VkMemoryPropertyFlags required,
	VkMemoryPropertyFlags preferred, VulkanBuffer *buffer)
{
	if (!allocator || !allocator->ctx || !buffer || buffer->handle ||
		buffer->allocation.block || !size || !usage) {
		return false;
	}
	// These buffers use ordinary memory, not device-address allocations.
	if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
		return false;
	}
	VulkanBuffer created = {.size = size, .usage = usage};
	VkBufferCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = size,
		.usage = usage,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE,
	};
	if (!VULKAN_OK(vkCreateBuffer(
		    allocator->ctx->device, &info, nullptr, &created.handle))) {
		return false;
	}
	if (!Vulkan_AllocateBufferMemory(allocator, created.handle, required,
		    preferred, &created.allocation)) {
		goto fail;
	}
	VkBindBufferMemoryInfo bind = {
		.sType = VK_STRUCTURE_TYPE_BIND_BUFFER_MEMORY_INFO,
		.buffer = created.handle,
		.memory = created.allocation.memory,
		.memoryOffset = created.allocation.offset,
	};
	if (!VULKAN_OK(vkBindBufferMemory2(allocator->ctx->device, 1, &bind))) {
		goto fail;
	}
	*buffer = created;
	return true;

fail:
	Vulkan_DestroyBuffer(allocator, &created);
	return false;
}

void Vulkan_DestroyBuffer(
	VulkanMemoryAllocator *allocator, VulkanBuffer *buffer)
{
	if (!allocator || !allocator->ctx || !buffer) {
		return;
	}
	vkDestroyBuffer(allocator->ctx->device, buffer->handle, nullptr);
	Vulkan_FreeMemory(allocator, &buffer->allocation);
	*buffer = (VulkanBuffer){};
}

bool Vulkan_WriteBuffer(VulkanMemoryAllocator *allocator,
	const VulkanBuffer *buffer, VkDeviceSize offset, VkDeviceSize size,
	const void *data)
{
	return buffer && buffer->handle && offset <= buffer->size &&
		size <= buffer->size - offset &&
		Vulkan_WriteMemory(
			allocator, &buffer->allocation, offset, size, data);
}

bool Vulkan_ReadBuffer(VulkanMemoryAllocator *allocator,
	const VulkanBuffer *buffer, VkDeviceSize offset, VkDeviceSize size,
	void *data)
{
	return buffer && buffer->handle && offset <= buffer->size &&
		size <= buffer->size - offset &&
		Vulkan_ReadMemory(
			allocator, &buffer->allocation, offset, size, data);
}

bool Vulkan_UploadBuffer(VulkanMemoryAllocator *allocator, VkCommandPool pool,
	const VulkanBuffer *destination, VkDeviceSize offset, VkDeviceSize size,
	const void *data, VulkanBufferUpload *upload)
{
	if (!allocator || !allocator->ctx || !pool || !destination ||
		!destination->handle ||
		!(destination->usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT) ||
		!size || offset > destination->size ||
		size > destination->size - offset || !data || !upload ||
		upload->staging.handle || upload->commands.pool) {
		return false;
	}
	if (!Vulkan_CreateBuffer(allocator, size,
		    VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
		    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &upload->staging) ||
		!Vulkan_WriteBuffer(
			allocator, &upload->staging, 0, size, data) ||
		!Vulkan_BeginSingleTimeCommands(
			allocator->ctx, pool, &upload->commands)) {
		goto fail;
	}
	VkBufferMemoryBarrier2 barrier = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
		.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
		.srcAccessMask = VK_ACCESS_2_MEMORY_READ_BIT |
			VK_ACCESS_2_MEMORY_WRITE_BIT,
		.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
		.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.buffer = destination->handle,
		.offset = offset,
		.size = size,
	};
	VkDependencyInfo dependency = {
		.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
		.bufferMemoryBarrierCount = 1,
		.pBufferMemoryBarriers = &barrier,
	};
	VkCommandBuffer commands = upload->commands.buffer;
	vkCmdPipelineBarrier2(commands, &dependency);
	VkBufferCopy2 region = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_COPY_2,
		.dstOffset = offset,
		.size = size,
	};
	VkCopyBufferInfo2 copy = {
		.sType = VK_STRUCTURE_TYPE_COPY_BUFFER_INFO_2,
		.srcBuffer = upload->staging.handle,
		.dstBuffer = destination->handle,
		.regionCount = 1,
		.pRegions = &region,
	};
	vkCmdCopyBuffer2(commands, &copy);
	barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
	barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT |
		VK_PIPELINE_STAGE_2_HOST_BIT;
	barrier.dstAccessMask =
		VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
	vkCmdPipelineBarrier2(commands, &dependency);
	if (!Vulkan_EndSingleTimeCommands(allocator->ctx, &upload->commands)) {
		// A failed wait leaves both command and staging resources
		// alive.
		if (!upload->commands.buffer) {
			Vulkan_DestroyBuffer(allocator, &upload->staging);
		}
		return false;
	}
	Vulkan_DestroyBuffer(allocator, &upload->staging);
	return true;

fail:
	Vulkan_DestroyBufferUpload(allocator, upload);
	return false;
}

bool Vulkan_DestroyBufferUpload(
	VulkanMemoryAllocator *allocator, VulkanBufferUpload *upload)
{
	if (!allocator || !allocator->ctx || !upload) {
		return false;
	}
	bool success = Vulkan_DestroySingleTimeCommands(
		allocator->ctx, &upload->commands);
	if (!upload->commands.buffer) {
		Vulkan_DestroyBuffer(allocator, &upload->staging);
	}
	return success;
}
