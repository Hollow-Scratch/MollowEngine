#include "Memory.h"
#include "Debug.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct VulkanMemoryRegion {
	VkDeviceSize offset;
	VkDeviceSize size;
	bool available;
} VulkanMemoryRegion;

struct VulkanMemoryBlock {
	VkDeviceMemory memory;
	VkDeviceSize size;
	uint32_t type;
	bool dedicated;
	void *mapped;
	vector regions;
};

static bool alignSize(
	VkDeviceSize size, VkDeviceSize alignment, VkDeviceSize *aligned)
{
	if (!alignment) {
		return false;
	}
	VkDeviceSize padding = (alignment - size % alignment) % alignment;
	if (size > UINT64_MAX - padding) {
		return false;
	}
	*aligned = size + padding;
	return true;
}

static void destroyBlock(
	VulkanMemoryAllocator *allocator, VulkanMemoryBlock *block)
{
	if (block->mapped) {
		vkUnmapMemory(allocator->ctx->device, block->memory);
	}
	vkFreeMemory(allocator->ctx->device, block->memory, nullptr);
	vector_free(&block->regions);
	free(block);
}

bool Vulkan_InitMemoryAllocator(VulkanContext *ctx, VkDeviceSize blockSize,
	VulkanMemoryAllocator *allocator)
{
	if (!ctx || !ctx->device || !ctx->physicalDevice || !allocator ||
		allocator->ctx) {
		return false;
	}
	VkPhysicalDeviceProperties properties;
	vkGetPhysicalDeviceProperties(ctx->physicalDevice, &properties);
	*allocator = (VulkanMemoryAllocator){
		.ctx = ctx,
		.limits = properties.limits,
		.blockSize = blockSize ? blockSize : 16 * 1024 * 1024,
		.blocks = VECTOR_INIT(VulkanMemoryBlock *),
	};
	vkGetPhysicalDeviceMemoryProperties(
		ctx->physicalDevice, &allocator->memoryProperties);
	return true;
}

bool Vulkan_FindMemoryType(const VulkanMemoryAllocator *allocator,
	uint32_t typeBits, VkMemoryPropertyFlags required,
	VkMemoryPropertyFlags preferred, uint32_t *type)
{
	uint32_t fallback = UINT32_MAX;
	for (uint32_t i = 0; i < allocator->memoryProperties.memoryTypeCount;
		++i) {
		VkMemoryPropertyFlags flags =
			allocator->memoryProperties.memoryTypes[i]
				.propertyFlags;
		if (!(typeBits & (1u << i)) || (flags & required) != required) {
			continue;
		}
		if ((flags & preferred) == preferred) {
			*type = i;
			return true;
		}
		if (fallback == UINT32_MAX) {
			fallback = i;
		}
	}
	if (fallback == UINT32_MAX) {
		return false;
	}
	*type = fallback;
	return true;
}

static VkResult takeRegion(VulkanMemoryBlock *block, VkDeviceSize size,
	VkDeviceSize reservedSize, VkDeviceSize alignment,
	VulkanMemoryAllocation *allocation)
{
	for (size_t i = 0; i < block->regions.lenght; ++i) {
		VulkanMemoryRegion region =
			VECTOR_GET(&block->regions, VulkanMemoryRegion, i);
		VkDeviceSize offset;
		if (!region.available ||
			!alignSize(region.offset, alignment, &offset) ||
			offset - region.offset > region.size ||
			reservedSize > region.size - (offset - region.offset)) {
			continue;
		}
		VkDeviceSize prefix = offset - region.offset;
		VkDeviceSize suffix = region.size - prefix - reservedSize;
		size_t extra = (prefix != 0) + (suffix != 0);
		// Reserve metadata before changing any region. Free never needs
		// to grow it.
		if (block->regions.lenght > SIZE_MAX - extra ||
			(block->regions.lenght + extra >
					block->regions.capacity &&
				!vector_resize(&block->regions,
					block->regions.lenght + extra))) {
			return VK_ERROR_OUT_OF_HOST_MEMORY;
		}
		VulkanMemoryRegion *regions = block->regions.data;
		memmove(&regions[i + 1 + extra], &regions[i + 1],
			(block->regions.lenght - i - 1) * sizeof(*regions));
		size_t index = i;
		if (prefix) {
			regions[index++] = (VulkanMemoryRegion){
				region.offset, prefix, true};
		}
		regions[index++] =
			(VulkanMemoryRegion){offset, reservedSize, false};
		if (suffix) {
			regions[index] = (VulkanMemoryRegion){
				offset + reservedSize, suffix, true};
		}
		block->regions.lenght += extra;
		*allocation = (VulkanMemoryAllocation){
			.memory = block->memory,
			.offset = offset,
			.size = size,
			.block = block,
		};
		return VK_SUCCESS;
	}
	return VK_NOT_READY;
}

bool Vulkan_AllocateBufferMemory(VulkanMemoryAllocator *allocator,
	VkBuffer buffer, VkMemoryPropertyFlags required,
	VkMemoryPropertyFlags preferred, VulkanMemoryAllocation *allocation)
{
	if (!allocator || !allocator->ctx || !buffer || !allocation ||
		allocation->block) {
		return false;
	}
	VkMemoryDedicatedRequirements dedicated = {
		.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS,
	};
	VkMemoryRequirements2 requirements = {
		.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2,
		.pNext = &dedicated,
	};
	VkBufferMemoryRequirementsInfo2 query = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_REQUIREMENTS_INFO_2,
		.buffer = buffer,
	};
	vkGetBufferMemoryRequirements2(
		allocator->ctx->device, &query, &requirements);
	const VkMemoryRequirements *req = &requirements.memoryRequirements;
	uint32_t type;
	if (!Vulkan_FindMemoryType(allocator, req->memoryTypeBits, required,
		    preferred, &type)) {
		fprintf(stderr, "No compatible Vulkan buffer memory type\n");
		return false;
	}
	bool needsDedicated = dedicated.requiresDedicatedAllocation ||
		dedicated.prefersDedicatedAllocation;
	VkMemoryPropertyFlags flags =
		allocator->memoryProperties.memoryTypes[type].propertyFlags;
	VkDeviceSize alignment = req->alignment;
	VkDeviceSize reservedSize = req->size;
	if (!needsDedicated && (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) &&
		!(flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
		VkDeviceSize atom = allocator->limits.nonCoherentAtomSize;
		if (alignment < atom) {
			alignment = atom;
		}
		if (!alignSize(reservedSize, atom, &reservedSize)) {
			return false;
		}
	}
	if (!needsDedicated) {
		for (size_t i = 0; i < allocator->blocks.lenght; ++i) {
			VulkanMemoryBlock *block = VECTOR_GET(
				&allocator->blocks, VulkanMemoryBlock *, i);
			if (block->dedicated || block->type != type) {
				continue;
			}
			VkResult result = takeRegion(block, req->size, reservedSize, alignment, allocation);
			if (result != VK_NOT_READY) {
				return Vulkan_ResultSucceeded(result, "Vulkan memory region allocation");
			}
		}
	}
	if (allocator->blocks.lenght >=
		allocator->limits.maxMemoryAllocationCount) {
		fprintf(stderr, "Vulkan memory block limit reached\n");
		return false;
	}
	VkDeviceSize blockSize = reservedSize;
	if (!needsDedicated && blockSize < allocator->blockSize) {
		blockSize = allocator->blockSize;
	}
	uint32_t heap = allocator->memoryProperties.memoryTypes[type].heapIndex;
	VkDeviceSize heapSize =
		allocator->memoryProperties.memoryHeaps[heap].size;
	if (blockSize > heapSize) {
		blockSize = heapSize;
	}
	if (blockSize < reservedSize) {
		return false;
	}
	VulkanMemoryBlock *block = calloc(1, sizeof(*block));
	if (!block) {
		return false;
	}
	block->regions = VECTOR_INIT(VulkanMemoryRegion);
	block->size = blockSize;
	block->type = type;
	block->dedicated = needsDedicated;
	VulkanMemoryRegion region = {0, blockSize, true};
	if (!vector_append(&block->regions, &region)) {
		destroyBlock(allocator, block);
		return false;
	}
	VkMemoryDedicatedAllocateInfo dedicatedInfo = {
		.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,
		.buffer = buffer,
	};
	VkMemoryAllocateInfo info = {
		.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
		.pNext = needsDedicated ? &dedicatedInfo : nullptr,
		.allocationSize = blockSize,
		.memoryTypeIndex = type,
	};
	if (!VULKAN_OK(vkAllocateMemory(
		    allocator->ctx->device, &info, nullptr, &block->memory))) {
		block->memory = VK_NULL_HANDLE;
		destroyBlock(allocator, block);
		return false;
	}
	if (takeRegion(block, req->size, reservedSize, alignment, allocation) != VK_SUCCESS) {
		destroyBlock(allocator, block);
		return false;
	}
	if (!vector_append(&allocator->blocks, &block)) {
		destroyBlock(allocator, block);
		*allocation = (VulkanMemoryAllocation){};
		return false;
	}
	return true;
}

void Vulkan_FreeMemory(
	VulkanMemoryAllocator *allocator, VulkanMemoryAllocation *allocation)
{
	if (!allocation || !allocation->block) {
		return;
	}
	VulkanMemoryBlock *block = allocation->block;
	VulkanMemoryRegion *regions = block->regions.data;
	for (size_t i = 0; i < block->regions.lenght; ++i) {
		if (regions[i].available ||
			regions[i].offset != allocation->offset) {
			continue;
		}
		regions[i].available = true;
		// Merge in place, including both neighbors when the middle is
		// released.
		for (size_t j = 0; j + 1 < block->regions.lenght;) {
			if (regions[j].available && regions[j + 1].available) {
				regions[j].size += regions[j + 1].size;
				memmove(&regions[j + 1], &regions[j + 2],
					(block->regions.lenght - j - 2) *
						sizeof(*regions));
				--block->regions.lenght;
			} else {
				++j;
			}
		}
		break;
	}
	if (block->dedicated) {
		VulkanMemoryBlock **blocks = allocator->blocks.data;
		for (size_t i = 0; i < allocator->blocks.lenght; ++i) {
			if (blocks[i] == block) {
				memmove(&blocks[i], &blocks[i + 1],
					(allocator->blocks.lenght - i - 1) *
						sizeof(*blocks));
				--allocator->blocks.lenght;
				break;
			}
		}
		destroyBlock(allocator, block);
	}
	*allocation = (VulkanMemoryAllocation){};
}

bool Vulkan_DestroyMemoryAllocator(VulkanMemoryAllocator *allocator)
{
	if (!allocator || !allocator->ctx) {
		return true;
	}
	for (size_t i = 0; i < allocator->blocks.lenght; ++i) {
		VulkanMemoryBlock *block =
			VECTOR_GET(&allocator->blocks, VulkanMemoryBlock *, i);
		for (size_t j = 0; j < block->regions.lenght; ++j) {
			if (!VECTOR_GET(&block->regions, VulkanMemoryRegion, j)
					.available) {
				fprintf(stderr,
					"Cannot destroy Vulkan allocator with "
					"live regions\n");
				return false;
			}
		}
	}
	for (size_t i = 0; i < allocator->blocks.lenght; ++i) {
		destroyBlock(allocator,
			VECTOR_GET(&allocator->blocks, VulkanMemoryBlock *, i));
	}
	vector_free(&allocator->blocks);
	*allocator = (VulkanMemoryAllocator){};
	return true;
}

static void *mapRegion(VulkanMemoryAllocator *allocator,
	const VulkanMemoryAllocation *allocation, VkDeviceSize offset,
	VkDeviceSize size)
{
	if (!allocator || !allocator->ctx || !allocation ||
		!allocation->block || offset > allocation->size ||
		size > allocation->size - offset) {
		return nullptr;
	}
	VulkanMemoryBlock *block = allocation->block;
	if (block->size > SIZE_MAX ||
		!(allocator->memoryProperties.memoryTypes[block->type]
				.propertyFlags &
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
		return nullptr;
	}
	if (!block->mapped) {
		void *mapped;
		if (!VULKAN_OK(vkMapMemory(allocator->ctx->device,
			    block->memory, 0, VK_WHOLE_SIZE, 0, &mapped))) {
			return nullptr;
		}
		block->mapped = mapped;
	}
	return (unsigned char *)block->mapped + allocation->offset + offset;
}

static bool syncMappedRange(VulkanMemoryAllocator *allocator,
	const VulkanMemoryAllocation *allocation, VkDeviceSize offset,
	VkDeviceSize size, bool invalidate)
{
	VulkanMemoryBlock *block = allocation->block;
	if (!size ||
		(allocator->memoryProperties.memoryTypes[block->type]
				.propertyFlags &
			VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
		return true;
	}
	VkDeviceSize atom = allocator->limits.nonCoherentAtomSize;
	VkDeviceSize start = allocation->offset + offset;
	VkDeviceSize end = start + size;
	start -= start % atom;
	VkDeviceSize padding = (atom - end % atom) % atom;
	// A final partial atom may end at the end of the memory object.
	end += padding > block->size - end ? block->size - end : padding;
	VkMappedMemoryRange range = {
		.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
		.memory = block->memory,
		.offset = start,
		.size = end - start,
	};
	return invalidate ? VULKAN_OK(vkInvalidateMappedMemoryRanges(
				    allocator->ctx->device, 1, &range))
			  : VULKAN_OK(vkFlushMappedMemoryRanges(
				    allocator->ctx->device, 1, &range));
}

bool Vulkan_WriteMemory(VulkanMemoryAllocator *allocator,
	const VulkanMemoryAllocation *allocation, VkDeviceSize offset,
	VkDeviceSize size, const void *data)
{
	if (!data || size > SIZE_MAX) {
		return false;
	}
	void *mapped = mapRegion(allocator, allocation, offset, size);
	if (!mapped) {
		return false;
	}
	memcpy(mapped, data, (size_t)size);
	return syncMappedRange(allocator, allocation, offset, size, false);
}

bool Vulkan_ReadMemory(VulkanMemoryAllocator *allocator,
	const VulkanMemoryAllocation *allocation, VkDeviceSize offset,
	VkDeviceSize size, void *data)
{
	if (!data || size > SIZE_MAX) {
		return false;
	}
	void *mapped = mapRegion(allocator, allocation, offset, size);
	if (!mapped ||
		!syncMappedRange(allocator, allocation, offset, size, true)) {
		return false;
	}
	memcpy(data, mapped, (size_t)size);
	return true;
}
