#ifndef HOLLOW_VULKAN_VALIDATION_LAYER_HEADER
#define HOLLOW_VULKAN_VALIDATION_LAYER_HEADER

#include "Context.h"

#include <stdbool.h>

bool Vulkan_InitValidationLayers(VkInstanceCreateInfo *createInfo);
bool Vulkan_CheckDebugUtilsSupport(void);
bool Vulkan_CheckValidationFeaturesSupport(void);
void Vulkan_PopulateDebugMessengerCreateInfo(
	VkDebugUtilsMessengerCreateInfoEXT *createInfo);
bool Vulkan_CreateDebugMessenger(VulkanContext *ctx,
	const VkDebugUtilsMessengerCreateInfoEXT *createInfo);
void Vulkan_DestroyDebugMessenger(VulkanContext *ctx);

#endif
