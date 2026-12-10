#include "Renderer.h"
#include "Command.h"
#include "Debug.h"
#include "Swapchain.h"

// Two meshes occupy regions of the same vertex/index buffers. Indices are
// local to each mesh; firstIndex and vertexOffset select their regions.
static const VulkanVertex vertices[] = {
	{{-0.9f, 0.5f}, {1.0f, 0.2f, 0.1f}},
	{{-0.5f, -0.5f}, {0.2f, 1.0f, 0.3f}},
	{{-0.1f, 0.5f}, {0.2f, 0.3f, 1.0f}},
	{{0.1f, -0.5f}, {0.1f, 0.8f, 1.0f}},
	{{0.9f, -0.5f}, {0.8f, 0.2f, 1.0f}},
	{{0.9f, 0.5f}, {1.0f, 0.8f, 0.1f}},
	{{0.1f, 0.5f}, {0.2f, 1.0f, 0.6f}},
};
static const uint16_t indices[] = {0, 1, 2, 0, 1, 2, 2, 3, 0};
static const struct {
	uint32_t firstIndex;
	uint32_t indexCount;
	int32_t vertexOffset;
} meshes[] = {{0, 3, 0}, {3, 6, 3}};

static bool createGeometry(VulkanContext *ctx, VulkanRenderer *renderer)
{
	return Vulkan_InitMemoryAllocator(ctx, 0, &renderer->memory) &&
		Vulkan_CreateBuffer(&renderer->memory, sizeof(vertices),
			VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
				VK_BUFFER_USAGE_TRANSFER_DST_BIT,
			VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0,
			&renderer->vertices) &&
		Vulkan_CreateBuffer(&renderer->memory, sizeof(indices),
			VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
				VK_BUFFER_USAGE_TRANSFER_DST_BIT,
			VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0,
			&renderer->indices) &&
		Vulkan_UploadBuffer(&renderer->memory, renderer->commandPool,
			&renderer->vertices, 0, sizeof(vertices), vertices,
			&renderer->upload) &&
		Vulkan_UploadBuffer(&renderer->memory, renderer->commandPool,
			&renderer->indices, 0, sizeof(indices), indices,
			&renderer->upload);
}

static bool recreateSwapchain(VulkanContext *ctx, VulkanRenderer *renderer,
	VkExtent2D framebufferExtent)
{
	// Core 1.3 WSI teardown convention; explicit presentation retirement
	// would require swapchain_maintenance1 presentation fences (see
	// README).
	if (!VULKAN_OK(vkDeviceWaitIdle(ctx->device))) {
		return false;
	}
	// Reset recorded references before releasing their attachments.
	if (!Vulkan_ResetCommandPool(ctx, renderer->commandPool)) {
		return false;
	}
	Vulkan_DestroySwapchain(ctx);
	VkResult result = Vulkan_CreateSwapchain(ctx, framebufferExtent);
	if (result == VK_NOT_READY || result == VK_ERROR_OUT_OF_DATE_KHR) {
		return true;
	}
	if (!Vulkan_ResultSucceeded(result, "Vulkan_CreateSwapchain")) {
		return false;
	}
	if (renderer->pipeline.colorFormat != ctx->swapchain.imageFormat) {
		Vulkan_DestroyPipeline(ctx, &renderer->pipeline);
		if (!Vulkan_CreatePipeline(ctx, ctx->swapchain.imageFormat,
			    &renderer->pipeline)) {
			return false;
		}
	}
	renderer->swapchainDirty = false;
	return true;
}

static bool recordGeometry(VulkanContext *ctx, VulkanRenderer *renderer,
	VkCommandBuffer commands, VulkanSwapchainImage *image)
{
	if (!Vulkan_ResetCommandBuffer(commands)) {
		return false;
	}
	VkCommandBufferBeginInfo begin = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
	};
	if (!VULKAN_OK(vkBeginCommandBuffer(commands, &begin))) {
		return false;
	}
	VkImageMemoryBarrier2 barrier = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
		// Chain the layout transition after the acquisition semaphore
		// wait.
		.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
		.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
		.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
		.oldLayout = image->layout,
		.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		// Separate graphics/present families use concurrent swapchain
		// sharing.
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = image->handle,
		.subresourceRange =
			{
				.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
				.levelCount = 1,
				.layerCount = 1,
			},
	};
	VkDependencyInfo dependency = {
		.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
		.imageMemoryBarrierCount = 1,
		.pImageMemoryBarriers = &barrier,
	};
	vkCmdPipelineBarrier2(commands, &dependency);

	VkRenderingAttachmentInfo color = {
		.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
		.imageView = image->view,
		.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
		.clearValue.color.float32 = {0.018f, 0.025f, 0.04f, 1.0f},
	};
	VkRenderingInfo rendering = {
		.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
		.renderArea.extent = ctx->swapchain.extent,
		.layerCount = 1,
		.colorAttachmentCount = 1,
		.pColorAttachments = &color,
	};
	VkViewport viewport = {
		.width = (float)ctx->swapchain.extent.width,
		.height = (float)ctx->swapchain.extent.height,
		.maxDepth = 1.0f,
	};
	VkRect2D scissor = {.extent = ctx->swapchain.extent};
	vkCmdBeginRendering(commands, &rendering);
	vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
		renderer->pipeline.handle);
	vkCmdSetViewport(commands, 0, 1, &viewport);
	vkCmdSetScissor(commands, 0, 1, &scissor);
	VkDeviceSize vertexOffset = 0;
	vkCmdBindVertexBuffers(
		commands, 0, 1, &renderer->vertices.handle, &vertexOffset);
	vkCmdBindIndexBuffer(
		commands, renderer->indices.handle, 0, VK_INDEX_TYPE_UINT16);
	for (size_t i = 0; i < VULKAN_COUNT_OF(meshes); ++i) {
		vkCmdDrawIndexed(commands, meshes[i].indexCount, 1,
			meshes[i].firstIndex, meshes[i].vertexOffset, 0);
	}
	vkCmdEndRendering(commands);

	barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
	barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
	barrier.dstStageMask = VK_PIPELINE_STAGE_2_NONE;
	barrier.dstAccessMask = VK_ACCESS_2_NONE;
	barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	vkCmdPipelineBarrier2(commands, &dependency);
	return VULKAN_OK(vkEndCommandBuffer(commands));
}

bool Vulkan_InitRenderer(VulkanContext *ctx, VulkanRenderer *renderer)
{
	if (!ctx || !ctx->device || !renderer || renderer->commandPool) {
		return false;
	}
	if (!Vulkan_CreateCommandPool(ctx,
		    VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
		    &renderer->commandPool)) {
		goto fail;
	}
	VkCommandBuffer commands[VULKAN_FRAMES_IN_FLIGHT];
	if (!Vulkan_AllocateCommandBuffers(ctx, renderer->commandPool,
		    VULKAN_FRAMES_IN_FLIGHT, commands)) {
		goto fail;
	}
	VkFenceCreateInfo fence = {
		.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
		.flags = VK_FENCE_CREATE_SIGNALED_BIT,
	};
	VkSemaphoreCreateInfo semaphore = {
		.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
	};
	for (uint32_t i = 0; i < VULKAN_FRAMES_IN_FLIGHT; ++i) {
		VulkanFrame *frame = &renderer->frames[i];
		frame->commands = commands[i];
		if (!VULKAN_OK(vkCreateFence(
			    ctx->device, &fence, nullptr, &frame->fence))) {
			frame->fence = VK_NULL_HANDLE;
			goto fail;
		}
		if (!VULKAN_OK(vkCreateSemaphore(ctx->device, &semaphore,
			    nullptr, &frame->imageAvailable))) {
			frame->imageAvailable = VK_NULL_HANDLE;
			goto fail;
		}
	}
	if (!createGeometry(ctx, renderer)) {
		goto fail;
	}
	renderer->swapchainDirty = true;
	return true;

fail:
	Vulkan_DestroyRenderer(ctx, renderer);
	return false;
}

bool Vulkan_DrawFrame(VulkanContext *ctx, VulkanRenderer *renderer,
	VkExtent2D framebufferExtent, bool resized)
{
	renderer->swapchainDirty |= resized;
	if (!framebufferExtent.width || !framebufferExtent.height) {
		renderer->swapchainDirty = true;
		return true;
	}
	if (renderer->swapchainDirty) {
		if (!recreateSwapchain(ctx, renderer, framebufferExtent)) {
			return false;
		}
		if (renderer->swapchainDirty) {
			return true;
		}
	}
	VulkanFrame *frame = &renderer->frames[renderer->frameIndex];
	if (!VULKAN_OK(vkWaitForFences(
		    ctx->device, 1, &frame->fence, VK_TRUE, UINT64_MAX))) {
		return false;
	}
	uint32_t index;
	// A finite timeout keeps event handling responsive when presentation
	// stops.
	const uint64_t acquireTimeoutNs = 100000000;
	VkResult acquire = vkAcquireNextImageKHR(ctx->device,
		ctx->swapchain.handle, acquireTimeoutNs, frame->imageAvailable,
		VK_NULL_HANDLE, &index);
	if (acquire == VK_TIMEOUT || acquire == VK_NOT_READY) {
		return true;
	}
	if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
		renderer->swapchainDirty = true;
		return true;
	}
	if (acquire != VK_SUBOPTIMAL_KHR &&
		!Vulkan_ResultSucceeded(acquire, "vkAcquireNextImageKHR")) {
		return false;
	}
	// A suboptimal acquisition still signals imageAvailable: render and
	// present it before rebuilding, so the semaphore is consumed and the
	// image released.
	frame->acquisitionPending = true;
	VulkanSwapchainImage *image = &ctx->swapchain.images[index];
	if (!recordGeometry(ctx, renderer, frame->commands, image)) {
		return false;
	}
	VkSemaphoreSubmitInfo wait = {
		.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
		.semaphore = frame->imageAvailable,
		.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
	};
	VkCommandBufferSubmitInfo commands = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
		.commandBuffer = frame->commands,
	};
	// Waiting for this image's acquisition also retires its previous
	// present wait. Frame fences alone do not make renderFinished safe to
	// reuse.
	VkSemaphoreSubmitInfo signal = {
		.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
		.semaphore = image->renderFinished,
		.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
	};
	VkSubmitInfo2 submit = {
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
		.waitSemaphoreInfoCount = 1,
		.pWaitSemaphoreInfos = &wait,
		.commandBufferInfoCount = 1,
		.pCommandBufferInfos = &commands,
		.signalSemaphoreInfoCount = 1,
		.pSignalSemaphoreInfos = &signal,
	};
	// Reset only once a submission is ready; early acquisition returns must
	// leave the fence signaled. A failed submit is fatal to this renderer.
	if (!VULKAN_OK(vkResetFences(ctx->device, 1, &frame->fence)) ||
		!VULKAN_OK(vkQueueSubmit2(
			ctx->graphicsQueue, 1, &submit, frame->fence))) {
		return false;
	}
	image->layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	frame->acquisitionPending = false;
	VkPresentInfoKHR present = {
		.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &image->renderFinished,
		.swapchainCount = 1,
		.pSwapchains = &ctx->swapchain.handle,
		.pImageIndices = &index,
	};
	VkResult result = vkQueuePresentKHR(ctx->presentQueue, &present);
	if (result != VK_ERROR_OUT_OF_DATE_KHR && result != VK_SUBOPTIMAL_KHR &&
		!Vulkan_ResultSucceeded(result, "vkQueuePresentKHR")) {
		return false;
	}
	renderer->frameIndex =
		(renderer->frameIndex + 1) % VULKAN_FRAMES_IN_FLIGHT;
	if (acquire == VK_SUBOPTIMAL_KHR || result != VK_SUCCESS) {
		renderer->swapchainDirty = true;
	}
	return true;
}

bool Vulkan_DestroyRenderer(VulkanContext *ctx, VulkanRenderer *renderer)
{
	if (!ctx || !ctx->device || !renderer) {
		return false;
	}
	// Recording or submission can fail after acquisition. Consume its
	// signal before destroying the semaphore, without waiting on an
	// unsubmitted fence.
	for (uint32_t i = 0; i < VULKAN_FRAMES_IN_FLIGHT; ++i) {
		VulkanFrame *frame = &renderer->frames[i];
		if (!frame->acquisitionPending) {
			continue;
		}
		VkSemaphoreSubmitInfo wait = {
			.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
			.semaphore = frame->imageAvailable,
			.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
		};
		VkSubmitInfo2 submit = {
			.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
			.waitSemaphoreInfoCount = 1,
			.pWaitSemaphoreInfos = &wait,
		};
		VkResult result = vkQueueSubmit2(
			ctx->graphicsQueue, 1, &submit, VK_NULL_HANDLE);
		if (!Vulkan_ResultSucceeded(result, "vkQueueSubmit2") &&
			result != VK_ERROR_DEVICE_LOST) {
			return false;
		}
		frame->acquisitionPending = false;
	}
	VkResult result = vkDeviceWaitIdle(ctx->device);
	if (!Vulkan_ResultSucceeded(result, "vkDeviceWaitIdle") &&
		result != VK_ERROR_DEVICE_LOST) {
		return false;
	}
	if (renderer->memory.ctx &&
		!Vulkan_DestroyBufferUpload(
			&renderer->memory, &renderer->upload) &&
		renderer->upload.commands.buffer) {
		return false;
	}
	Vulkan_DestroyCommandPool(ctx, &renderer->commandPool);
	Vulkan_DestroyBuffer(&renderer->memory, &renderer->indices);
	Vulkan_DestroyBuffer(&renderer->memory, &renderer->vertices);
	if (!Vulkan_DestroyMemoryAllocator(&renderer->memory)) {
		return false;
	}
	Vulkan_DestroySwapchain(ctx);
	Vulkan_DestroyPipeline(ctx, &renderer->pipeline);
	for (uint32_t i = 0; i < VULKAN_FRAMES_IN_FLIGHT; ++i) {
		VulkanFrame *frame = &renderer->frames[i];
		vkDestroySemaphore(ctx->device, frame->imageAvailable, nullptr);
		vkDestroyFence(ctx->device, frame->fence, nullptr);
	}
	*renderer = (VulkanRenderer){};
	return true;
}
