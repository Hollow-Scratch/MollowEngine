#include "Vulkan/Buffer.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *memoryFailure;
static uint32_t memoryTypeMask = UINT32_MAX;
static VkDeviceSize extraAlignment;
static bool forceDedicated;
static unsigned liveMemory, dedicatedAllocations, flushes, invalidations;
static VkMappedMemoryRange lastFlush;

static bool failMemory(const char *operation)
{
	if (!memoryFailure || strcmp(memoryFailure, operation)) {
		return false;
	}
	memoryFailure = nullptr;
	return true;
}

VkResult __real_vkCreateBuffer(VkDevice, const VkBufferCreateInfo *, const VkAllocationCallbacks *, VkBuffer *);
VkResult __wrap_vkCreateBuffer(VkDevice device, const VkBufferCreateInfo *info,
	const VkAllocationCallbacks *callbacks, VkBuffer *buffer)
{
	if (failMemory("vkCreateBuffer")) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	return __real_vkCreateBuffer(device, info, callbacks, buffer);
}

VkResult __real_vkAllocateMemory(VkDevice, const VkMemoryAllocateInfo *, const VkAllocationCallbacks *, VkDeviceMemory *);
VkResult __wrap_vkAllocateMemory(VkDevice device, const VkMemoryAllocateInfo *info,
	const VkAllocationCallbacks *callbacks, VkDeviceMemory *memory)
{
	if (failMemory("vkAllocateMemory")) {
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	VkResult result = __real_vkAllocateMemory(device, info, callbacks, memory);
	if (result == VK_SUCCESS) {
		++liveMemory;
		const VkMemoryDedicatedAllocateInfo *dedicated = info->pNext;
		if (dedicated && dedicated->sType == VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO) {
			assert(dedicated->buffer);
			++dedicatedAllocations;
		}
	}
	return result;
}

void __real_vkFreeMemory(VkDevice, VkDeviceMemory, const VkAllocationCallbacks *);
void __wrap_vkFreeMemory(VkDevice device, VkDeviceMemory memory, const VkAllocationCallbacks *callbacks)
{
	if (memory) {
		assert(liveMemory);
		--liveMemory;
	}
	__real_vkFreeMemory(device, memory, callbacks);
}

VkResult __real_vkBindBufferMemory2(VkDevice, uint32_t, const VkBindBufferMemoryInfo *);
VkResult __wrap_vkBindBufferMemory2(VkDevice device, uint32_t count, const VkBindBufferMemoryInfo *info)
{
	if (failMemory("vkBindBufferMemory2")) {
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	return __real_vkBindBufferMemory2(device, count, info);
}

VkResult __real_vkMapMemory(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkMemoryMapFlags, void **);
VkResult __wrap_vkMapMemory(VkDevice device, VkDeviceMemory memory, VkDeviceSize offset,
	VkDeviceSize size, VkMemoryMapFlags flags, void **mapped)
{
	if (failMemory("vkMapMemory")) {
		return VK_ERROR_MEMORY_MAP_FAILED;
	}
	return __real_vkMapMemory(device, memory, offset, size, flags, mapped);
}

void __real_vkGetBufferMemoryRequirements2(VkDevice, const VkBufferMemoryRequirementsInfo2 *, VkMemoryRequirements2 *);
void __wrap_vkGetBufferMemoryRequirements2(VkDevice device,
	const VkBufferMemoryRequirementsInfo2 *info, VkMemoryRequirements2 *requirements)
{
	__real_vkGetBufferMemoryRequirements2(device, info, requirements);
	requirements->memoryRequirements.memoryTypeBits &= memoryTypeMask;
	if (requirements->memoryRequirements.alignment < extraAlignment) {
		requirements->memoryRequirements.alignment = extraAlignment;
	}
	if (forceDedicated) {
		VkMemoryDedicatedRequirements *dedicated = requirements->pNext;
		assert(dedicated && dedicated->sType == VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS);
		dedicated->requiresDedicatedAllocation = VK_TRUE;
		dedicated->prefersDedicatedAllocation = VK_TRUE;
	}
}

VkResult __real_vkFlushMappedMemoryRanges(VkDevice, uint32_t, const VkMappedMemoryRange *);
VkResult __wrap_vkFlushMappedMemoryRanges(VkDevice device, uint32_t count, const VkMappedMemoryRange *ranges)
{
	if (failMemory("vkFlushMappedMemoryRanges")) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	assert(count == 1);
	++flushes;
	lastFlush = ranges[0];
	return __real_vkFlushMappedMemoryRanges(device, count, ranges);
}

VkResult __real_vkInvalidateMappedMemoryRanges(VkDevice, uint32_t, const VkMappedMemoryRange *);
VkResult __wrap_vkInvalidateMappedMemoryRanges(VkDevice device, uint32_t count, const VkMappedMemoryRange *ranges)
{
	++invalidations;
	return __real_vkInvalidateMappedMemoryRanges(device, count, ranges);
}

static void createHostBuffer(VulkanMemoryAllocator *allocator, VkDeviceSize size,
	VkBufferUsageFlags usage, VulkanBuffer *buffer)
{
	assert(Vulkan_CreateBuffer(allocator, size, usage,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, buffer));
	VkMemoryRequirements requirements;
	vkGetBufferMemoryRequirements(allocator->ctx->device, buffer->handle, &requirements);
	assert(buffer->allocation.offset % requirements.alignment == 0);
	assert(buffer->allocation.size >= requirements.size);
}

static void testRegions(VulkanContext *ctx)
{
	VulkanMemoryAllocator allocator = {};
	assert(Vulkan_InitMemoryAllocator(ctx, 4096, &allocator));
	uint32_t type;
	assert(!Vulkan_FindMemoryType(&allocator, 0, 0, 0, &type));
	VulkanMemoryAllocator synthetic = {};
	synthetic.memoryProperties.memoryTypeCount = 2;
	synthetic.memoryProperties.memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
	synthetic.memoryProperties.memoryTypes[1].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	assert(Vulkan_FindMemoryType(&synthetic, 3, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &type) && type == 1);
	assert(Vulkan_FindMemoryType(&synthetic, 1, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &type) && type == 0);
	assert(!Vulkan_FindMemoryType(&synthetic, 3, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, &type));

	VulkanBuffer a = {}, b = {}, c = {}, reused = {};
	createHostBuffer(&allocator, 13, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &a);
	createHostBuffer(&allocator, 131, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &b);
	createHostBuffer(&allocator, 197, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &c);
	assert(a.allocation.memory == b.allocation.memory && b.allocation.memory == c.allocation.memory);
	assert(a.allocation.offset + a.allocation.size <= b.allocation.offset);
	assert(b.allocation.offset + b.allocation.size <= c.allocation.offset);
	assert(allocator.blocks.lenght == 1);
	assert(!Vulkan_DestroyMemoryAllocator(&allocator));
	const unsigned char data[] = {1, 2, 3, 4, 5};
	unsigned char readback[sizeof(data)];
	assert(Vulkan_WriteBuffer(&allocator, &a, 3, sizeof(data), data));
	assert(Vulkan_ReadBuffer(&allocator, &a, 3, sizeof(readback), readback));
	assert(!memcmp(data, readback, sizeof(data)));
	assert(!Vulkan_WriteBuffer(&allocator, &a, 12, sizeof(data), data));
	assert(!Vulkan_WriteBuffer(&allocator, &a, UINT64_MAX, sizeof(data), data));
	VkDeviceMemory memory = b.allocation.memory;
	VkDeviceSize offset = b.allocation.offset;
	VkDeviceSize end = offset + b.allocation.size;
	Vulkan_DestroyBuffer(&allocator, &b);
	createHostBuffer(&allocator, 131, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &reused);
	assert(reused.allocation.memory == memory && reused.allocation.offset == offset);
	Vulkan_DestroyBuffer(&allocator, &a);
	Vulkan_DestroyBuffer(&allocator, &reused);
	createHostBuffer(&allocator, end, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &a);
	assert(a.allocation.memory == memory && a.allocation.offset == 0);
	Vulkan_DestroyBuffer(&allocator, &c);
	Vulkan_DestroyBuffer(&allocator, &a);

	createHostBuffer(&allocator, 13, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &a);
	extraAlignment = 1024;
	createHostBuffer(&allocator, 17, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, &b);
	assert(b.allocation.offset == 1024);
	extraAlignment = 0;
	createHostBuffer(&allocator, 257, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &c);
	assert(c.allocation.offset >= a.allocation.offset + a.allocation.size);
	assert(c.allocation.offset + c.allocation.size <= b.allocation.offset);
	Vulkan_DestroyBuffer(&allocator, &a);
	Vulkan_DestroyBuffer(&allocator, &b);
	Vulkan_DestroyBuffer(&allocator, &c);
	createHostBuffer(&allocator, 4096, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &a);
	assert(a.allocation.memory == memory && a.allocation.offset == 0);
	createHostBuffer(&allocator, 5000, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &b);
	assert(b.allocation.memory != memory && allocator.blocks.lenght == 2);
	Vulkan_DestroyBuffer(&allocator, &a);
	Vulkan_DestroyBuffer(&allocator, &b);

	unsigned before = dedicatedAllocations;
	forceDedicated = true;
	createHostBuffer(&allocator, 17, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &a);
	forceDedicated = false;
	assert(a.allocation.offset == 0 && dedicatedAllocations == before + 1);
	assert(allocator.blocks.lenght == 3);
	Vulkan_DestroyBuffer(&allocator, &a);
	assert(allocator.blocks.lenght == 2);
	memoryTypeMask = 0;
	assert(!Vulkan_CreateBuffer(&allocator, 64, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, 0, &a));
	assert(!a.handle && !a.allocation.block);
	memoryTypeMask = UINT32_MAX;
	assert(Vulkan_DestroyMemoryAllocator(&allocator));
	assert(!liveMemory);
	fprintf(stderr, "TEST memory sharing, alignment gaps, reuse, coalescing, block growth, dedicated allocation: PASS\n");
}

static void testNonCoherent(VulkanContext *ctx)
{
	VulkanMemoryAllocator allocator = {};
	assert(Vulkan_InitMemoryAllocator(ctx, 4096, &allocator));
	VulkanBuffer probe = {};
	createHostBuffer(&allocator, 17, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &probe);
	VkMemoryRequirements requirements;
	vkGetBufferMemoryRequirements(ctx->device, probe.handle, &requirements);
	Vulkan_DestroyBuffer(&allocator, &probe);
	assert(Vulkan_DestroyMemoryAllocator(&allocator));
	assert(Vulkan_InitMemoryAllocator(ctx, 4096, &allocator));
	uint32_t selected = UINT32_MAX;
	for (uint32_t i = 0; i < allocator.memoryProperties.memoryTypeCount; ++i) {
		VkMemoryPropertyFlags flags = allocator.memoryProperties.memoryTypes[i].propertyFlags;
		if ((requirements.memoryTypeBits & (1u << i)) && (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) &&
			!(flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
			selected = i;
			break;
		}
	}
	bool native = selected != UINT32_MAX;
	if (!native) {
		assert(Vulkan_FindMemoryType(&allocator, requirements.memoryTypeBits,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, 0, &selected));
		// Conservative simulation: flushing coherent memory is valid, but
		// this does not establish behavior on native non-coherent hardware.
		allocator.memoryProperties.memoryTypes[selected].propertyFlags &= ~VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	}
	if (allocator.limits.nonCoherentAtomSize < 256) {
		allocator.limits.nonCoherentAtomSize = 256;
	}
	memoryTypeMask = 1u << selected;
	VulkanBuffer a = {}, b = {};
	createHostBuffer(&allocator, 17, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &a);
	createHostBuffer(&allocator, 17, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &b);
	VkDeviceSize atom = allocator.limits.nonCoherentAtomSize;
	assert(a.allocation.memory == b.allocation.memory);
	assert(b.allocation.offset >= a.allocation.offset + atom && b.allocation.offset % atom == 0);
	unsigned char data[] = {2, 4, 6}, output[3];
	unsigned flushCount = flushes, invalidateCount = invalidations;
	assert(Vulkan_WriteBuffer(&allocator, &b, 3, sizeof(data), data));
	assert(flushes == flushCount + 1 && lastFlush.offset == b.allocation.offset && lastFlush.size == atom);
	assert(Vulkan_ReadBuffer(&allocator, &b, 3, sizeof(output), output));
	assert(invalidations == invalidateCount + 1 && !memcmp(data, output, sizeof(data)));
	memoryFailure = "vkFlushMappedMemoryRanges";
	assert(!Vulkan_WriteBuffer(&allocator, &b, 3, sizeof(data), data) && !memoryFailure);
	assert(Vulkan_WriteBuffer(&allocator, &b, 3, sizeof(data), data));
	Vulkan_DestroyBuffer(&allocator, &a);
	Vulkan_DestroyBuffer(&allocator, &b);
	forceDedicated = true;
	createHostBuffer(&allocator, 17, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &a);
	forceDedicated = false;
	assert(Vulkan_WriteBuffer(&allocator, &a, 15, 1, data));
	assert(lastFlush.offset == 0 && lastFlush.size <= a.allocation.size);
	Vulkan_DestroyBuffer(&allocator, &a);
	memoryTypeMask = UINT32_MAX;
	assert(Vulkan_DestroyMemoryAllocator(&allocator));
	fprintf(stderr, "TEST atom isolation, flush/invalidate, dedicated end-of-memory range: PASS (%s)\n",
		native ? "native non-coherent type" : "conservative simulation on coherent memory; native hardware unavailable");
}

static void testMemoryFailures(VulkanContext *ctx)
{
	const char *failures[] = {"vkCreateBuffer", "vkAllocateMemory", "vkBindBufferMemory2", "vkMapMemory"};
	for (unsigned i = 0; i < sizeof(failures) / sizeof(*failures); ++i) {
		VulkanMemoryAllocator allocator = {};
		VulkanBuffer buffer = {};
		assert(Vulkan_InitMemoryAllocator(ctx, 4096, &allocator));
		memoryFailure = failures[i];
		bool ok = Vulkan_CreateBuffer(&allocator, 64, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, 0, &buffer);
		if (ok) {
			unsigned char data = 3;
			ok = Vulkan_WriteBuffer(&allocator, &buffer, 0, 1, &data);
		}
		assert(!ok && !memoryFailure);
		Vulkan_DestroyBuffer(&allocator, &buffer);
		assert(Vulkan_DestroyMemoryAllocator(&allocator));
		assert(!liveMemory);
		fprintf(stderr, "TEST buffer cleanup after %s failure: PASS\n", failures[i]);
	}
}

void Vulkan_TestMemory(VulkanContext *ctx)
{
	testRegions(ctx);
	testNonCoherent(ctx);
	testMemoryFailures(ctx);
}
