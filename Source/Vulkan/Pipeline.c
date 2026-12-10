#include "Pipeline.h"
#include "Debug.h"

#include <stddef.h>
#include <stdint.h>

// #embed emits bytes; Vulkan requires 32-bit aligned SPIR-V.
alignas(uint32_t) static const unsigned char vertexCode[] = {
#embed "triangle.vert.spv"
};
alignas(uint32_t) static const unsigned char fragmentCode[] = {
#embed "triangle.frag.spv"
};

static_assert(
	sizeof(vertexCode) > 0 && sizeof(vertexCode) % sizeof(uint32_t) == 0,
	"Vertex SPIR-V must contain complete 32-bit words");
static_assert(sizeof(fragmentCode) > 0 &&
		sizeof(fragmentCode) % sizeof(uint32_t) == 0,
	"Fragment SPIR-V must contain complete 32-bit words");

static bool createShader(VkDevice device, const unsigned char *code,
	size_t size, VkShaderModule *shader)
{
	VkShaderModuleCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
		.codeSize = size,
		.pCode = (const uint32_t *)code,
	};
	if (!VULKAN_OK(vkCreateShaderModule(device, &info, nullptr, shader))) {
		*shader = VK_NULL_HANDLE;
		return false;
	}
	return true;
}

bool Vulkan_CreatePipeline(
	VulkanContext *ctx, VkFormat colorFormat, VulkanPipeline *pipeline)
{
	if (!ctx || !ctx->device || !pipeline || pipeline->handle ||
		pipeline->layout || colorFormat == VK_FORMAT_UNDEFINED) {
		return false;
	}
	VkShaderModule vertexShader = VK_NULL_HANDLE;
	VkShaderModule fragmentShader = VK_NULL_HANDLE;
	VulkanPipeline created = {.colorFormat = colorFormat};
	bool success = false;
	if (!createShader(ctx->device, vertexCode, sizeof(vertexCode),
		    &vertexShader) ||
		!createShader(ctx->device, fragmentCode, sizeof(fragmentCode),
			&fragmentShader)) {
		goto done;
	}
	VkPipelineLayoutCreateInfo layout = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
	};
	if (!VULKAN_OK(vkCreatePipelineLayout(
		    ctx->device, &layout, nullptr, &created.layout))) {
		created.layout = VK_NULL_HANDLE;
		goto done;
	}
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
	VkVertexInputBindingDescription binding = {
		.binding = 0,
		.stride = sizeof(VulkanVertex),
		.inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
	};
	VkVertexInputAttributeDescription attributes[] = {
		{.location = 0,
			.binding = 0,
			.format = VK_FORMAT_R32G32_SFLOAT,
			.offset = offsetof(VulkanVertex, position)},
		{.location = 1,
			.binding = 0,
			.format = VK_FORMAT_R32G32B32_SFLOAT,
			.offset = offsetof(VulkanVertex, color)},
	};
	VkPipelineVertexInputStateCreateInfo vertexInput = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
		.vertexBindingDescriptionCount = 1,
		.pVertexBindingDescriptions = &binding,
		.vertexAttributeDescriptionCount = VULKAN_COUNT_OF(attributes),
		.pVertexAttributeDescriptions = attributes,
	};
	VkPipelineInputAssemblyStateCreateInfo assembly = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
	};
	VkPipelineViewportStateCreateInfo viewportState = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
		.viewportCount = 1,
		.scissorCount = 1,
	};
	const VkDynamicState states[] = {
		VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
	VkPipelineDynamicStateCreateInfo dynamic = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
		.dynamicStateCount = VULKAN_COUNT_OF(states),
		.pDynamicStates = states,
	};
	VkPipelineRasterizationStateCreateInfo raster = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
		.polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_NONE,
		.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
		.lineWidth = 1.0f,
	};
	VkPipelineMultisampleStateCreateInfo samples = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
	};
	VkPipelineColorBlendAttachmentState attachment = {
		.blendEnable = VK_FALSE,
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
	VkPipelineRenderingCreateInfo rendering = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
		.colorAttachmentCount = 1,
		.pColorAttachmentFormats = &colorFormat,
	};
	VkGraphicsPipelineCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.pNext = &rendering,
		.stageCount = VULKAN_COUNT_OF(stages),
		.pStages = stages,
		.pVertexInputState = &vertexInput,
		.pInputAssemblyState = &assembly,
		.pViewportState = &viewportState,
		.pRasterizationState = &raster,
		.pMultisampleState = &samples,
		.pColorBlendState = &blend,
		.pDynamicState = &dynamic,
		.layout = created.layout,
	};
	success = VULKAN_OK(vkCreateGraphicsPipelines(ctx->device,
		VK_NULL_HANDLE, 1, &info, nullptr, &created.handle));

done:
	vkDestroyShaderModule(ctx->device, fragmentShader, nullptr);
	vkDestroyShaderModule(ctx->device, vertexShader, nullptr);
	if (success) {
		*pipeline = created;
	} else {
		Vulkan_DestroyPipeline(ctx, &created);
	}
	return success;
}

void Vulkan_DestroyPipeline(VulkanContext *ctx, VulkanPipeline *pipeline)
{
	if (!ctx || !ctx->device || !pipeline) {
		return;
	}
	vkDestroyPipeline(ctx->device, pipeline->handle, nullptr);
	vkDestroyPipelineLayout(ctx->device, pipeline->layout, nullptr);
	*pipeline = (VulkanPipeline){};
}
