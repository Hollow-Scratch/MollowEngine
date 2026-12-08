#include "Vulkan.h"
#include "../Platform.h"
#include "Context.h"
#include "Debug.h"
#include "Device.h"
#include "Instance.h"
#include "Surface.h"
#include "Swapchain.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

static VulkanContext vulkanContext;
static VulkanContext *const ctx = &vulkanContext;

static VkPipelineLayout pipelineLayout;
static VkShaderModule vertexShader, fragmentShader;
static VkFence frameFence;
static VkSemaphore imageAvailable;

typedef struct VulkanSwapchainImage {
	VkImageView view;
	VkFramebuffer framebuffer;
	VkCommandBuffer commands;
	VkSemaphore renderFinished;
} VulkanSwapchainImage;

static struct {
	VkRenderPass renderPass;
	VkPipeline pipeline;
	VkCommandPool commandPool;
	uint32_t imageCount;
	VulkanSwapchainImage *images;
} renderResources;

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
	return VULKAN_OK(
		vkCreateShaderModule(ctx->device, &info, nullptr, shader));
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
	return VULKAN_OK(vkCreateRenderPass(
		ctx->device, &info, nullptr, &renderResources.renderPass));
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
		.renderPass = renderResources.renderPass,
	};
	return VULKAN_OK(vkCreateGraphicsPipelines(ctx->device, VK_NULL_HANDLE,
		1, &info, nullptr, &renderResources.pipeline));
}

static bool recordTriangle(VulkanSwapchainImage *image)
{
	VkCommandBufferAllocateInfo allocate = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = renderResources.commandPool,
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
		.renderPass = renderResources.renderPass,
		.framebuffer = image->framebuffer,
		.renderArea.extent = ctx->swapchain.extent,
		.clearValueCount = 1,
		.pClearValues = &clear,
	};
	vkCmdBeginRenderPass(
		image->commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
	vkCmdBindPipeline(image->commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
		renderResources.pipeline);
	vkCmdDraw(image->commands, 3, 1, 0, 0);
	vkCmdEndRenderPass(image->commands);
	return VULKAN_OK(vkEndCommandBuffer(image->commands));
}

static bool prepareImage(
	VulkanSwapchainImage *image, VkImage handle, VkFormat format)
{
	VkImageViewCreateInfo view = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.image = handle,
		.viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = format,
		.subresourceRange =
			{
				.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
				.levelCount = 1,
				.layerCount = 1,
			},
	};
	if (!VULKAN_OK(vkCreateImageView(
		    ctx->device, &view, nullptr, &image->view))) {
		return false;
	}
	VkFramebufferCreateInfo framebuffer = {
		.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
		.renderPass = renderResources.renderPass,
		.attachmentCount = 1,
		.pAttachments = &image->view,
		.width = ctx->swapchain.extent.width,
		.height = ctx->swapchain.extent.height,
		.layers = 1,
	};
	VkSemaphoreCreateInfo semaphore = {
		.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	return VULKAN_OK(vkCreateFramebuffer(ctx->device, &framebuffer, nullptr,
		       &image->framebuffer)) &&
		VULKAN_OK(vkCreateSemaphore(ctx->device, &semaphore, nullptr,
			&image->renderFinished)) &&
		recordTriangle(image);
}

static bool prepareSwapchainImages(void)
{
	const uint32_t count = ctx->swapchain.imageCount;
	renderResources.images = calloc(count, sizeof(*renderResources.images));
	if (!renderResources.images) {
		return false;
	}
	renderResources.imageCount = count;
	for (uint32_t i = 0; i < count; ++i) {
		if (!prepareImage(&renderResources.images[i],
			    ctx->swapchain.images[i],
			    ctx->swapchain.imageFormat)) {
			return false;
		}
	}
	return true;
}

static void destroySwapchainResources(void)
{
	vkDestroyCommandPool(ctx->device, renderResources.commandPool, nullptr);
	for (uint32_t i = 0; i < renderResources.imageCount; ++i) {
		VulkanSwapchainImage *image = &renderResources.images[i];
		vkDestroySemaphore(ctx->device, image->renderFinished, nullptr);
		vkDestroyFramebuffer(ctx->device, image->framebuffer, nullptr);
		vkDestroyImageView(ctx->device, image->view, nullptr);
	}
	free(renderResources.images);
	vkDestroyPipeline(ctx->device, renderResources.pipeline, nullptr);
	vkDestroyRenderPass(ctx->device, renderResources.renderPass, nullptr);
	renderResources = (typeof(renderResources)){};
	Vulkan_DestroySwapchain(ctx);
}

static bool recreateSwapchain(void)
{
	if (ctx->swapchain.handle) {
		if (!VULKAN_OK(vkDeviceWaitIdle(ctx->device))) {
			return false;
		}
		destroySwapchainResources();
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
		    &renderResources.commandPool)) ||
		!createRenderPass(ctx->swapchain.imageFormat) ||
		!createPipeline() || !prepareSwapchainImages()) {
		return false;
	}
	framebufferResized = false;
	return true;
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
	if (!Vulkan_CreateInstance(ctx) || !createSurface(ctx) ||
		!Vulkan_SelectPhysicalDevice(ctx) ||
		!Vulkan_CreateLogicalDevice(ctx)) {
		return false;
	}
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
			fragmentCode, sizeof(fragmentCode), &fragmentShader) ||
		!VULKAN_OK(vkCreatePipelineLayout(
			ctx->device, &layout, nullptr, &pipelineLayout)) ||
		!VULKAN_OK(vkCreateFence(
			ctx->device, &fence, nullptr, &frameFence)) ||
		!VULKAN_OK(vkCreateSemaphore(
			ctx->device, &semaphore, nullptr, &imageAvailable))) {
		return false;
	}
	glfwSetFramebufferSizeCallback(window, framebufferSizeChanged);
	framebufferResized = true;
	return recreateSwapchain();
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
	VulkanSwapchainImage *image = &renderResources.images[index];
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
		VULKAN_OK(vkDeviceWaitIdle(ctx->device));
		destroySwapchainResources();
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
	*ctx = (VulkanContext){};
}
