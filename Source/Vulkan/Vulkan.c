#include "Vulkan.h"
#include "../Platform.h"
#include "Context.h"
#include "Debug.h"
#include "Device.h"
#include "Instance.h"
#include "Surface.h"
#include "Swapchain.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static VulkanContext vulkanContext;
static VulkanContext *const ctx = &vulkanContext;

static VkPipelineLayout pipelineLayout;
static VkShaderModule vertexShader, fragmentShader;
static VkFence frameFence;
static VkSemaphore imageAvailable;

static bool framebufferResized;
static const uint32_t vertexCode[] = {
#include "triangle.vert.inc"
};
static const uint32_t fragmentCode[] = {
#include "triangle.frag.inc"
};

static bool createShader(
	const uint32_t *code, size_t size, VkShaderModule *shader)
{
	VkShaderModuleCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
		.codeSize = size,
		.pCode = code,
	};
	if (!VULKAN_OK(vkCreateShaderModule(
		    ctx->device, &info, nullptr, shader))) {
		*shader = VK_NULL_HANDLE;
		return false;
	}
	return true;
}

static bool createRenderPass(VkFormat format)
{
	VkAttachmentDescription color = {
		.format = format,
		.samples = VK_SAMPLE_COUNT_1_BIT,
		.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
		.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
		.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
	};
	VkAttachmentReference attachment = {
		0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
	VkSubpassDescription subpass = {
		.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
		.colorAttachmentCount = 1,
		.pColorAttachments = &attachment,
	};
	VkSubpassDependency dependency = {
		.srcSubpass = VK_SUBPASS_EXTERNAL,
		.dstSubpass = 0,
		.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
		.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
		.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
	};
	VkRenderPassCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
		.attachmentCount = 1,
		.pAttachments = &color,
		.subpassCount = 1,
		.pSubpasses = &subpass,
		.dependencyCount = 1,
		.pDependencies = &dependency,
	};
	if (!VULKAN_OK(vkCreateRenderPass(
		    ctx->device, &info, nullptr, &ctx->swapchain.renderPass))) {
		ctx->swapchain.renderPass = VK_NULL_HANDLE;
		return false;
	}
	return true;
}

static bool createPipeline(void)
{
	VkPipelineShaderStageCreateInfo stages[] = {
		{.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = vertexShader,
			.pName = "main"},
		{.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = fragmentShader,
			.pName = "main"},
	};
	VkPipelineVertexInputStateCreateInfo vertexInput = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
	};
	VkPipelineInputAssemblyStateCreateInfo assembly = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
	};
	VkViewport viewport = {
		.width = (float)ctx->swapchain.extent.width,
		.height = (float)ctx->swapchain.extent.height,
		.maxDepth = 1.0f,
	};
	VkRect2D scissor = {.extent = ctx->swapchain.extent};
	VkPipelineViewportStateCreateInfo viewportState = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
		.viewportCount = 1,
		.pViewports = &viewport,
		.scissorCount = 1,
		.pScissors = &scissor,
	};
	VkPipelineRasterizationStateCreateInfo raster = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
		.polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_NONE,
		.lineWidth = 1.0f,
	};
	VkPipelineMultisampleStateCreateInfo samples = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
	};
	VkPipelineColorBlendAttachmentState attachment = {
		.colorWriteMask = VK_COLOR_COMPONENT_R_BIT |
			VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
			VK_COLOR_COMPONENT_A_BIT,
	};
	VkPipelineColorBlendStateCreateInfo blend = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
		.attachmentCount = 1,
		.pAttachments = &attachment,
	};
	VkGraphicsPipelineCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.stageCount = VULKAN_COUNT_OF(stages),
		.pStages = stages,
		.pVertexInputState = &vertexInput,
		.pInputAssemblyState = &assembly,
		.pViewportState = &viewportState,
		.pRasterizationState = &raster,
		.pMultisampleState = &samples,
		.pColorBlendState = &blend,
		.layout = pipelineLayout,
		.renderPass = ctx->swapchain.renderPass,
	};
	return VULKAN_OK(vkCreateGraphicsPipelines(ctx->device, VK_NULL_HANDLE,
		1, &info, nullptr, &ctx->swapchain.pipeline));
}

static bool recordTriangle(VulkanSwapchainImage *image)
{
	VkCommandBufferAllocateInfo allocate = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = ctx->swapchain.commandPool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = 1,
	};
	if (!VULKAN_OK(vkAllocateCommandBuffers(
		    ctx->device, &allocate, &image->commands))) {
		return false;
	}
	VkCommandBufferBeginInfo begin = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	if (!VULKAN_OK(vkBeginCommandBuffer(image->commands, &begin))) {
		return false;
	}
	VkClearValue clear = {.color.float32 = {0.018f, 0.025f, 0.04f, 1.0f}};
	VkRenderPassBeginInfo pass = {
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
		.renderPass = ctx->swapchain.renderPass,
		.framebuffer = image->framebuffer,
		.renderArea.extent = ctx->swapchain.extent,
		.clearValueCount = 1,
		.pClearValues = &clear,
	};
	vkCmdBeginRenderPass(
		image->commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
	vkCmdBindPipeline(image->commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
		ctx->swapchain.pipeline);
	vkCmdDraw(image->commands, 3, 1, 0, 0);
	vkCmdEndRenderPass(image->commands);
	return VULKAN_OK(vkEndCommandBuffer(image->commands));
}

static bool prepareImage(VulkanSwapchainImage *image)
{
	VkFramebufferCreateInfo framebuffer = {
		.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
		.renderPass = ctx->swapchain.renderPass,
		.attachmentCount = 1,
		.pAttachments = &image->view,
		.width = ctx->swapchain.extent.width,
		.height = ctx->swapchain.extent.height,
		.layers = 1,
	};
	VkSemaphoreCreateInfo semaphore = {
		.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	if (!VULKAN_OK(vkCreateFramebuffer(
		    ctx->device, &framebuffer, nullptr, &image->framebuffer))) {
		image->framebuffer = VK_NULL_HANDLE;
		return false;
	}
	if (!VULKAN_OK(vkCreateSemaphore(ctx->device, &semaphore, nullptr,
		    &image->renderFinished))) {
		image->renderFinished = VK_NULL_HANDLE;
		return false;
	}
	return recordTriangle(image);
}

static bool recreateSwapchain(void)
{
	if (ctx->swapchain.handle) {
		if (!VULKAN_OK(vkDeviceWaitIdle(ctx->device))) {
			return false;
		}
		Vulkan_DestroySwapchain(ctx);
	}
	int width, height;
	glfwGetFramebufferSize(window, &width, &height);
	VkExtent2D framebufferExtent = {
		.width = (uint32_t)width,
		.height = (uint32_t)height,
	};
	VkResult result = Vulkan_CreateSwapchain(ctx, framebufferExtent);
	if (result == VK_NOT_READY) {
		if (!WindowShouldClose()) {
			glfwWaitEvents();
		}
		return true;
	}
	if (result == VK_ERROR_OUT_OF_DATE_KHR) {
		return true;
	}
	if (!Vulkan_ResultSucceeded(result, "Vulkan_CreateSwapchain")) {
		return false;
	}
	VkCommandPoolCreateInfo pool = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.queueFamilyIndex = ctx->queueFamilies.graphics,
	};
	if (!VULKAN_OK(vkCreateCommandPool(ctx->device, &pool, nullptr,
		    &ctx->swapchain.commandPool))) {
		ctx->swapchain.commandPool = VK_NULL_HANDLE;
		goto fail;
	}
	if (!createRenderPass(ctx->swapchain.imageFormat) ||
		!createPipeline()) {
		goto fail;
	}
	for (uint32_t i = 0; i < ctx->swapchain.imageCount; ++i) {
		if (!prepareImage(&ctx->swapchain.images[i])) {
			goto fail;
		}
	}
	framebufferResized = false;
	return true;

fail:
	Vulkan_DestroySwapchain(ctx);
	return false;
}

static void framebufferSizeChanged(
	GLFWwindow *resizedWindow, int width, int height)
{
	(void)resizedWindow;
	(void)width;
	(void)height;
	framebufferResized = true;
}

bool Vulkan_Init(void)
{
	if (ctx->instance) {
		return false;
	}
	if (!Vulkan_CreateInstance(ctx) || !createSurface(ctx) ||
		!Vulkan_SelectPhysicalDevice(ctx) ||
		!Vulkan_CreateLogicalDevice(ctx)) {
		goto fail;
	}
	glfwSetFramebufferSizeCallback(window, framebufferSizeChanged);
	VkPipelineLayoutCreateInfo layout = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	VkFenceCreateInfo fence = {
		.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
		.flags = VK_FENCE_CREATE_SIGNALED_BIT,
	};
	VkSemaphoreCreateInfo semaphore = {
		.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	if (!createShader(vertexCode, sizeof(vertexCode), &vertexShader) ||
		!createShader(
			fragmentCode, sizeof(fragmentCode), &fragmentShader)) {
		goto fail;
	}
	if (!VULKAN_OK(vkCreatePipelineLayout(
		    ctx->device, &layout, nullptr, &pipelineLayout))) {
		pipelineLayout = VK_NULL_HANDLE;
		goto fail;
	}
	if (!VULKAN_OK(
		    vkCreateFence(ctx->device, &fence, nullptr, &frameFence))) {
		frameFence = VK_NULL_HANDLE;
		goto fail;
	}
	if (!VULKAN_OK(vkCreateSemaphore(
		    ctx->device, &semaphore, nullptr, &imageAvailable))) {
		imageAvailable = VK_NULL_HANDLE;
		goto fail;
	}
	framebufferResized = true;
	if (recreateSwapchain()) {
		return true;
	}

fail:
	Vulkan_Shutdown();
	return false;
}

bool Vulkan_Draw(void)
{
	if (framebufferResized) {
		return recreateSwapchain();
	}
	if (!VULKAN_OK(vkWaitForFences(
		    ctx->device, 1, &frameFence, VK_TRUE, UINT64_MAX))) {
		return false;
	}
	uint32_t index;
	// Keep polling window events if the presentation engine pauses.
	const uint64_t acquireTimeoutNs = 100000000;
	VkResult acquire = vkAcquireNextImageKHR(ctx->device,
		ctx->swapchain.handle, acquireTimeoutNs, imageAvailable,
		VK_NULL_HANDLE, &index);
	if (acquire == VK_TIMEOUT) {
		return true;
	}
	if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
		framebufferResized = true;
		return true;
	}
	if (acquire != VK_SUBOPTIMAL_KHR &&
		!Vulkan_ResultSucceeded(acquire, "vkAcquireNextImageKHR")) {
		return false;
	}

	// Reacquiring this image also makes its presentation semaphore safe to
	// reuse.
	VulkanSwapchainImage *image = &ctx->swapchain.images[index];
	VkPipelineStageFlags waitStage =
		VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	VkSubmitInfo submit = {
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &imageAvailable,
		.pWaitDstStageMask = &waitStage,
		.commandBufferCount = 1,
		.pCommandBuffers = &image->commands,
		.signalSemaphoreCount = 1,
		.pSignalSemaphores = &image->renderFinished,
	};
	if (!VULKAN_OK(vkResetFences(ctx->device, 1, &frameFence)) ||
		!VULKAN_OK(vkQueueSubmit(
			ctx->graphicsQueue, 1, &submit, frameFence))) {
		return false;
	}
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
	if (acquire == VK_SUBOPTIMAL_KHR || result != VK_SUCCESS) {
		framebufferResized = true;
	}
	return true;
}

void Vulkan_Shutdown(void)
{
	if (ctx->device) {
		glfwSetFramebufferSizeCallback(window, nullptr);
		VULKAN_OK(vkDeviceWaitIdle(ctx->device));
		Vulkan_DestroySwapchain(ctx);
		vkDestroySemaphore(ctx->device, imageAvailable, nullptr);
		vkDestroyFence(ctx->device, frameFence, nullptr);
		vkDestroyPipelineLayout(ctx->device, pipelineLayout, nullptr);
		vkDestroyShaderModule(ctx->device, vertexShader, nullptr);
		vkDestroyShaderModule(ctx->device, fragmentShader, nullptr);
		Vulkan_DestroyLogicalDevice(ctx);
		imageAvailable = VK_NULL_HANDLE;
		frameFence = VK_NULL_HANDLE;
		pipelineLayout = VK_NULL_HANDLE;
		vertexShader = fragmentShader = VK_NULL_HANDLE;
	}
	destroySurface(ctx);
	Vulkan_DestroyInstance(ctx);
	*ctx = (typeof(*ctx)){};
}
