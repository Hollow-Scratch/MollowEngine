#include "Vulkan/Renderer.h"
#include "Platform.h"
#include "Vulkan/Command.h"
#include "Vulkan/Device.h"
#include "Vulkan/Instance.h"
#include "Vulkan/Surface.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *failure;
static int failureCountdown;
static VkResult acquireResult = VK_SUCCESS, presentResult = VK_SUCCESS;
static bool alternateFormat;
static VkFormat originalFormat;
static unsigned pipelineCreations, presentations;
static bool fail(const char *name)
{
	if (!failure || strcmp(failure, name) || --failureCountdown != 0) {
		return false;
	}
	failure = nullptr;
	return true;
}
#define WRAP_CREATE(name, Info, Handle)                                        \
	VkResult __real_##name(VkDevice, const Info *,                         \
		const VkAllocationCallbacks *, Handle *);                      \
	VkResult __wrap_##name(VkDevice device, const Info *info,              \
		const VkAllocationCallbacks *allocator, Handle *out)           \
	{                                                                      \
		if (fail(#name)) {                                             \
			return VK_ERROR_OUT_OF_HOST_MEMORY;                    \
		}                                                              \
		return __real_##name(device, info, allocator, out);            \
	}
WRAP_CREATE(vkCreateCommandPool, VkCommandPoolCreateInfo, VkCommandPool)
WRAP_CREATE(vkCreateFence, VkFenceCreateInfo, VkFence)
WRAP_CREATE(vkCreateSemaphore, VkSemaphoreCreateInfo, VkSemaphore)
WRAP_CREATE(vkCreateShaderModule, VkShaderModuleCreateInfo, VkShaderModule)
WRAP_CREATE(
	vkCreatePipelineLayout, VkPipelineLayoutCreateInfo, VkPipelineLayout)
WRAP_CREATE(vkCreateImageView, VkImageViewCreateInfo, VkImageView)

VkResult __real_vkAllocateCommandBuffers(
	VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
VkResult __wrap_vkAllocateCommandBuffers(VkDevice device,
	const VkCommandBufferAllocateInfo *info, VkCommandBuffer *commands)
{
	if (fail("vkAllocateCommandBuffers")) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	return __real_vkAllocateCommandBuffers(device, info, commands);
}

VkResult __real_vkEndCommandBuffer(VkCommandBuffer);
VkResult __wrap_vkEndCommandBuffer(VkCommandBuffer commands)
{
	if (fail("vkEndCommandBuffer")) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	return __real_vkEndCommandBuffer(commands);
}

VkResult __real_vkWaitForFences(
	VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t);
VkResult __wrap_vkWaitForFences(VkDevice device, uint32_t count,
	const VkFence *fences, VkBool32 waitAll, uint64_t timeout)
{
	if (fail("vkWaitForFences")) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	return __real_vkWaitForFences(device, count, fences, waitAll, timeout);
}

VkResult __real_vkCreateGraphicsPipelines(VkDevice, VkPipelineCache, uint32_t,
	const VkGraphicsPipelineCreateInfo *, const VkAllocationCallbacks *,
	VkPipeline *);
VkResult __wrap_vkCreateGraphicsPipelines(VkDevice device,
	VkPipelineCache cache, uint32_t count,
	const VkGraphicsPipelineCreateInfo *info,
	const VkAllocationCallbacks *allocator, VkPipeline *pipelines)
{
	++pipelineCreations;
	if (fail("vkCreateGraphicsPipelines")) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	return __real_vkCreateGraphicsPipelines(
		device, cache, count, info, allocator, pipelines);
}
VkResult __real_vkAcquireNextImageKHR(
	VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t *);
VkResult __wrap_vkAcquireNextImageKHR(VkDevice device, VkSwapchainKHR swapchain,
	uint64_t timeout, VkSemaphore available, VkFence fence, uint32_t *index)
{
	VkResult injected = acquireResult;
	acquireResult = VK_SUCCESS;
	if (injected != VK_SUCCESS && injected != VK_SUBOPTIMAL_KHR) {
		return injected;
	}
	VkResult result = __real_vkAcquireNextImageKHR(
		device, swapchain, timeout, available, fence, index);
	return result == VK_SUCCESS ? injected : result;
}
VkResult __real_vkQueuePresentKHR(VkQueue, const VkPresentInfoKHR *);
VkResult __wrap_vkQueuePresentKHR(
	VkQueue queue, const VkPresentInfoKHR *present)
{
	++presentations;
	VkResult result = __real_vkQueuePresentKHR(queue, present);
	VkResult injected = presentResult;
	presentResult = VK_SUCCESS;
	return result == VK_SUCCESS ? injected : result;
}
VkResult __real_vkBeginCommandBuffer(
	VkCommandBuffer, const VkCommandBufferBeginInfo *);
VkResult __wrap_vkBeginCommandBuffer(
	VkCommandBuffer commands, const VkCommandBufferBeginInfo *info)
{
	if (fail("vkBeginCommandBuffer")) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	return __real_vkBeginCommandBuffer(commands, info);
}
VkResult __real_vkQueueSubmit2(
	VkQueue, uint32_t, const VkSubmitInfo2 *, VkFence);
VkResult __wrap_vkQueueSubmit2(VkQueue queue, uint32_t count,
	const VkSubmitInfo2 *submits, VkFence fence)
{
	if (fail("vkQueueSubmit2")) {
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	return __real_vkQueueSubmit2(queue, count, submits, fence);
}
VkResult __real_vkGetPhysicalDeviceSurfaceFormatsKHR(
	VkPhysicalDevice, VkSurfaceKHR, uint32_t *, VkSurfaceFormatKHR *);
VkResult __wrap_vkGetPhysicalDeviceSurfaceFormatsKHR(VkPhysicalDevice device,
	VkSurfaceKHR surface, uint32_t *count, VkSurfaceFormatKHR *formats)
{
	VkResult result = __real_vkGetPhysicalDeviceSurfaceFormatsKHR(
		device, surface, count, formats);
	if (alternateFormat && result == VK_SUCCESS && formats) {
		for (uint32_t i = 0; i < *count; ++i) {
			if (formats[i].format != originalFormat) {
				formats[0] = formats[i];
				*count = 1;
				break;
			}
		}
	}
	return result;
}
static VkExtent2D extent(void)
{
	int width, height;
	Platform_GetFramebufferSize(&width, &height);
	return (VkExtent2D){(uint32_t)width, (uint32_t)height};
}
static void draw(VulkanContext *ctx, VulkanRenderer *renderer, bool resized)
{
	Platform_Update();
	assert(Vulkan_DrawFrame(ctx, renderer, extent(),
		resized | Platform_ConsumeFramebufferResize()));
}

static void testCommands(VulkanContext *ctx)
{
	VkCommandPool pool = VK_NULL_HANDLE;
	assert(Vulkan_CreateCommandPool(
		ctx, VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, &pool));
	VulkanSingleTimeCommands commands = {};

	// Read back a GPU write to prove End waits for completion before
	// freeing.
	VkBufferCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = 16,
		.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE,
	};
	VkBuffer buffer;
	assert(vkCreateBuffer(ctx->device, &info, nullptr, &buffer) ==
		VK_SUCCESS);
	VkMemoryRequirements requirements;
	vkGetBufferMemoryRequirements(ctx->device, buffer, &requirements);
	VkPhysicalDeviceMemoryProperties properties;
	vkGetPhysicalDeviceMemoryProperties(ctx->physicalDevice, &properties);
	uint32_t type = UINT32_MAX;
	VkMemoryPropertyFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	for (uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
		if ((requirements.memoryTypeBits & (1u << i)) &&
			(properties.memoryTypes[i].propertyFlags & flags) ==
				flags) {
			type = i;
			break;
		}
	}
	assert(type != UINT32_MAX);
	VkMemoryAllocateInfo allocate = {
		.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
		.allocationSize = requirements.size,
		.memoryTypeIndex = type,
	};
	VkDeviceMemory memory;
	assert(vkAllocateMemory(ctx->device, &allocate, nullptr, &memory) ==
		VK_SUCCESS);
	assert(vkBindBufferMemory(ctx->device, buffer, memory, 0) ==
		VK_SUCCESS);
	assert(Vulkan_BeginSingleTimeCommands(ctx, pool, &commands));
	vkCmdFillBuffer(commands.buffer, buffer, 0, info.size, 0x12345678);
	VkBufferMemoryBarrier2 barrier = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
		.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
		.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
		.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT,
		.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.buffer = buffer,
		.size = VK_WHOLE_SIZE,
	};
	VkDependencyInfo dependency = {
		.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
		.bufferMemoryBarrierCount = 1,
		.pBufferMemoryBarriers = &barrier,
	};
	vkCmdPipelineBarrier2(commands.buffer, &dependency);
	assert(Vulkan_EndSingleTimeCommands(ctx, &commands));
	assert(!commands.buffer && !commands.fence && !commands.pool);
	void *mapped;
	assert(vkMapMemory(ctx->device, memory, 0, info.size, 0, &mapped) ==
		VK_SUCCESS);
	const uint32_t *values = mapped;
	for (uint32_t i = 0; i < 4; ++i) {
		assert(values[i] == 0x12345678);
	}
	vkUnmapMemory(ctx->device, memory);
	vkDestroyBuffer(ctx->device, buffer, nullptr);
	vkFreeMemory(ctx->device, memory, nullptr);
	assert(Vulkan_BeginSingleTimeCommands(ctx, pool, &commands));
	assert(Vulkan_DestroySingleTimeCommands(ctx, &commands));
	assert(Vulkan_DestroySingleTimeCommands(ctx, &commands));
	fprintf(stderr,
		"TEST single-time GPU completion and recording cancellation: "
		"PASS\n");

	const char *failures[] = {"vkAllocateCommandBuffers",
		"vkBeginCommandBuffer", "vkEndCommandBuffer", "vkCreateFence",
		"vkQueueSubmit2", "vkWaitForFences"};
	for (unsigned i = 0; i < sizeof(failures) / sizeof(*failures); ++i) {
		failure = failures[i];
		failureCountdown = 1;
		bool ok = Vulkan_BeginSingleTimeCommands(ctx, pool, &commands);
		if (ok) {
			ok = Vulkan_EndSingleTimeCommands(ctx, &commands);
		}
		assert(!ok && !failure);
		if (!strcmp(failures[i], "vkWaitForFences")) {
			assert(commands.submitted && commands.buffer &&
				commands.fence);
		} else {
			assert(!commands.buffer && !commands.fence &&
				!commands.pool);
		}
		assert(Vulkan_DestroySingleTimeCommands(ctx, &commands));
		assert(!commands.buffer && !commands.fence && !commands.pool);
		fprintf(stderr,
			"TEST single-time cleanup after %s failure: PASS\n",
			failures[i]);
	}
	assert(Vulkan_ResetCommandPool(ctx, pool));
	Vulkan_DestroyCommandPool(ctx, &pool);
	Vulkan_DestroyCommandPool(ctx, &pool);
	assert(!pool);
}

int main(void)
{
	// Avoid loading the unrelated GTK decoration stack in the focused
	// harness. The regular application is tested separately with its
	// default decorations.
	glfwInitHint(GLFW_WAYLAND_LIBDECOR, GLFW_WAYLAND_DISABLE_LIBDECOR);
	WindowSpecification spec = {.Width = 800,
		.Height = 600,
		.Title = "Mollow Vulkan validation test"};
	assert(Platform_Init(&spec));
	VulkanContext ctx = {};
	VulkanRenderer renderer = {};
	assert(Vulkan_CreateInstance(&ctx) && createSurface(&ctx));
	assert(Vulkan_SelectPhysicalDevice(&ctx) &&
		Vulkan_CreateLogicalDevice(&ctx));
	fprintf(stderr, "TEST queues: graphics=%u present=%u\n",
		ctx.queueFamilies.graphics, ctx.queueFamilies.present);
	testCommands(&ctx);
	assert(Vulkan_InitRenderer(&ctx, &renderer));
	assert(Vulkan_DrawFrame(&ctx, &renderer, (VkExtent2D){}, false));
	assert(!ctx.swapchain.handle);
	for (int i = 0; i < 120; ++i) {
		draw(&ctx, &renderer, false);
	}
	assert(presentations > 100);
	unsigned count = pipelineCreations;
	assert(Vulkan_DrawFrame(&ctx, &renderer, (VkExtent2D){0, 0}, true));
	draw(&ctx, &renderer, false);
	assert(pipelineCreations == count);
	const VkResult acquisitions[] = {VK_TIMEOUT, VK_NOT_READY,
		VK_ERROR_OUT_OF_DATE_KHR, VK_SUBOPTIMAL_KHR};
	for (unsigned i = 0; i < sizeof(acquisitions) / sizeof(*acquisitions);
		++i) {
		acquireResult = acquisitions[i];
		draw(&ctx, &renderer, false);
		draw(&ctx, &renderer, false);
	}
	const VkResult presents[] = {
		VK_ERROR_OUT_OF_DATE_KHR, VK_SUBOPTIMAL_KHR};
	for (unsigned i = 0; i < 2; ++i) {
		presentResult = presents[i];
		draw(&ctx, &renderer, false);
		draw(&ctx, &renderer, false);
	}
	VkFormat previous = renderer.pipeline.colorFormat;
	originalFormat = previous;
	alternateFormat = true;
	draw(&ctx, &renderer, true);
	if (renderer.pipeline.colorFormat != previous) {
		assert(pipelineCreations == count + 1);
		fprintf(stderr, "TEST attachment format change: PASS\n");
	} else {
		fprintf(stderr,
			"SKIP attachment format change: only one surface "
			"format\n");
	}
	alternateFormat = false;
	draw(&ctx, &renderer, true);
	VkExtent2D previousExtent = ctx.swapchain.extent;
	GLFWmonitor *monitor = glfwGetPrimaryMonitor();
	assert(monitor);
	const GLFWvidmode *mode = glfwGetVideoMode(monitor);
	assert(mode);
	glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height,
		mode->refreshRate);
	for (int i = 0; i < 60; ++i) {
		draw(&ctx, &renderer, false);
	}
	assert(ctx.swapchain.extent.width != previousExtent.width ||
		ctx.swapchain.extent.height != previousExtent.height);
	glfwSetWindowMonitor(window, nullptr, 0, 0, 640, 480, 0);
	for (int i = 0; i < 60; ++i) {
		draw(&ctx, &renderer, false);
	}
	Vulkan_DestroyRenderer(&ctx, &renderer);
	Vulkan_DestroyRenderer(&ctx, &renderer);
	fprintf(stderr,
		"TEST rendering, zero extent, resize, format change, "
		"acquire/present results: PASS\n");
	const char *failures[] = {"vkCreateCommandPool",
		"vkAllocateCommandBuffers", "vkCreateFence",
		"vkCreateSemaphore", "vkCreateImageView",
		"vkCreateShaderModule", "vkCreatePipelineLayout",
		"vkCreateGraphicsPipelines", "vkBeginCommandBuffer",
		"vkQueueSubmit2"};
	for (unsigned i = 0; i < sizeof(failures) / sizeof(*failures); ++i) {
		failure = failures[i];
		failureCountdown =
			(!strcmp(failure, "vkCreateFence") ||
				!strcmp(failure, "vkCreateSemaphore") ||
				!strcmp(failure, "vkCreateImageView") ||
				!strcmp(failure, "vkCreateShaderModule"))
			? 2
			: 1;
		bool ok = Vulkan_InitRenderer(&ctx, &renderer);
		if (ok) {
			ok = Vulkan_DrawFrame(&ctx, &renderer, extent(), true);
		}
		assert(!ok && !failure);
		Vulkan_DestroyRenderer(&ctx, &renderer);
		fprintf(stderr, "TEST cleanup after %s failure: PASS\n",
			failures[i]);
	}
	// Fail the second image's presentation semaphore after both frame
	// semaphores.
	failure = "vkCreateSemaphore";
	failureCountdown = 4;
	assert(Vulkan_InitRenderer(&ctx, &renderer));
	assert(!Vulkan_DrawFrame(&ctx, &renderer, extent(), true));
	Vulkan_DestroyRenderer(&ctx, &renderer);
	assert(Vulkan_InitRenderer(&ctx, &renderer));
	for (int i = 0; i < 30; ++i) {
		draw(&ctx, &renderer, false);
	}
	Vulkan_DestroyRenderer(&ctx, &renderer);
	Vulkan_DestroyLogicalDevice(&ctx);
	destroySurface(&ctx);
	Vulkan_DestroyInstance(&ctx);
	Platform_Shutdown();
	fprintf(stderr, "TEST shutdown and reinitialization: PASS\n");
	return 0;
}
