#ifndef HOLLOW_VULKAN_BUFFER_HEADER
#define HOLLOW_VULKAN_BUFFER_HEADER

#include "Command.h"
#include "Memory.h"

typedef struct VulkanBuffer {
	VkBuffer handle;
	VulkanMemoryAllocation allocation;
	VkDeviceSize size;
	VkBufferUsageFlags usage;
} VulkanBuffer;

// Usage selects vertex/index, staging (TRANSFER_SRC), uniform, or storage.
// Zero-initialize buffers and destroy them before their allocator. Offsets in
// writes/uploads/bindings are buffer-relative, not allocation.offset.
bool Vulkan_CreateBuffer(VulkanMemoryAllocator *allocator, VkDeviceSize size,
	VkBufferUsageFlags usage, VkMemoryPropertyFlags required,
	VkMemoryPropertyFlags preferred, VulkanBuffer *buffer);
// The caller must finish all GPU use before destroying or writing a buffer.
void Vulkan_DestroyBuffer(
	VulkanMemoryAllocator *allocator, VulkanBuffer *buffer);
bool Vulkan_WriteBuffer(VulkanMemoryAllocator *allocator,
	const VulkanBuffer *buffer, VkDeviceSize offset, VkDeviceSize size,
	const void *data);
bool Vulkan_ReadBuffer(VulkanMemoryAllocator *allocator,
	const VulkanBuffer *buffer, VkDeviceSize offset, VkDeviceSize size,
	void *data);

typedef struct VulkanBufferUpload {
	VulkanBuffer staging;
	VulkanSingleTimeCommands commands;
} VulkanBufferUpload;

// Blocking graphics-queue upload into any region of a TRANSFER_DST buffer.
// Includes barriers around the copy for earlier/later use on that queue.
// Keep the allocator, pool, and destination alive until upload cleanup
// finishes. A failed wait retains staging and commands; retry
// DestroyBufferUpload before releasing those resources. No queue-idle wait is
// used. Zero-initialize upload.
bool Vulkan_UploadBuffer(VulkanMemoryAllocator *allocator, VkCommandPool pool,
	const VulkanBuffer *destination, VkDeviceSize offset, VkDeviceSize size,
	const void *data, VulkanBufferUpload *upload);
bool Vulkan_DestroyBufferUpload(
	VulkanMemoryAllocator *allocator, VulkanBufferUpload *upload);

#endif
