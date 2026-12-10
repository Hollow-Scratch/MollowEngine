#ifndef HOLLOW_VULKAN_PIPELINE_HEADER
#define HOLLOW_VULKAN_PIPELINE_HEADER

#include "Context.h"

typedef struct VulkanVertex {
	float position[2];
	float color[3];
} VulkanVertex;

typedef struct VulkanPipeline {
	VkPipeline handle;
	VkPipelineLayout layout;
	VkFormat colorFormat;
} VulkanPipeline;

// The pipeline owns its layout; shader modules are released after creation.
bool Vulkan_CreatePipeline(
	VulkanContext *ctx, VkFormat colorFormat, VulkanPipeline *pipeline);
void Vulkan_DestroyPipeline(VulkanContext *ctx, VulkanPipeline *pipeline);

#endif
