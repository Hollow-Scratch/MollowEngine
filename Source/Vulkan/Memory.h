#ifndef HOLLOW_VULKAN_MEMORY_HEADER
#define HOLLOW_VULKAN_MEMORY_HEADER

#include "../Vector.h"
#include "Context.h"

typedef struct VulkanMemoryBlock VulkanMemoryBlock;

typedef struct VulkanMemoryAllocator {
	VulkanContext *ctx;
	VkPhysicalDeviceMemoryProperties memoryProperties;
	VkPhysicalDeviceLimits limits;
	VkDeviceSize blockSize;
	vector blocks;
} VulkanMemoryAllocator;

typedef struct VulkanMemoryAllocation {
	VkDeviceMemory memory;
	VkDeviceSize offset;
	VkDeviceSize size;
	VulkanMemoryBlock *block;
} VulkanMemoryAllocation;

// Buffer-only allocator: no image tiling/granularity mixing, sparse memory,
// external memory, or device addresses. Zero-initialize owners; do not copy
// live allocations. Serialize host access. A zero block size selects 16 MiB.
bool Vulkan_InitMemoryAllocator(VulkanContext *ctx, VkDeviceSize blockSize,
	VulkanMemoryAllocator *allocator);
bool Vulkan_FindMemoryType(const VulkanMemoryAllocator *allocator,
	uint32_t typeBits, VkMemoryPropertyFlags required,
	VkMemoryPropertyFlags preferred, uint32_t *type);
bool Vulkan_AllocateBufferMemory(VulkanMemoryAllocator *allocator,
	VkBuffer buffer, VkMemoryPropertyFlags required,
	VkMemoryPropertyFlags preferred, VulkanMemoryAllocation *allocation);

// Destroy bound buffers and finish all GPU use before returning a region.
// Free does not allocate CPU memory and coalesces adjacent available regions.
void Vulkan_FreeMemory(
	VulkanMemoryAllocator *allocator, VulkanMemoryAllocation *allocation);
// Refuses to destroy an allocator with live allocations. Empty pooled blocks
// are cached until this call; dedicated blocks are freed with their region.
bool Vulkan_DestroyMemoryAllocator(VulkanMemoryAllocator *allocator);

// Offsets are relative to the allocation. Host-visible blocks stay mapped.
// Writes flush, reads invalidate non-coherent memory using atom-aligned ranges.
// The caller must wait for conflicting GPU accesses before either operation.
bool Vulkan_WriteMemory(VulkanMemoryAllocator *allocator,
	const VulkanMemoryAllocation *allocation, VkDeviceSize offset,
	VkDeviceSize size, const void *data);
bool Vulkan_ReadMemory(VulkanMemoryAllocator *allocator,
	const VulkanMemoryAllocation *allocation, VkDeviceSize offset,
	VkDeviceSize size, void *data);

#endif
