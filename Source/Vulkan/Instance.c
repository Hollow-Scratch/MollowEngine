#include "Instance.h"
#include "../Platform.h"
#include "Debug.h"
#include "ValidationLayer.h"

#include <stdio.h>
#include <stdlib.h>

bool Vulkan_CreateInstance(VulkanContext *ctx)
{
	VkApplicationInfo appInfo = {
		.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
		.pApplicationName = "HollowGame",
		.applicationVersion = VK_MAKE_VERSION(1, 0, 0),
		.pEngineName = "No Engine",
		.engineVersion = VK_MAKE_VERSION(1, 0, 0),
		.apiVersion = VK_API_VERSION_1_3,
	};

	uint32_t glfwExtensionCount = 0;
	const char **glfwExtensions =
		glfwGetRequiredInstanceExtensions(&glfwExtensionCount);

	if (!glfwExtensions) {
		fprintf(stderr, "Failed to get GLFW Vulkan extensions\n");
		return false;
	}

	VkInstanceCreateInfo createInfo = {
		.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
		.pApplicationInfo = &appInfo,
		.enabledExtensionCount = glfwExtensionCount,
		.ppEnabledExtensionNames = glfwExtensions,
	};
	if (!Vulkan_InitValidationLayers(&createInfo)) {
		return false;
	}

	bool useDebugUtils = createInfo.enabledLayerCount != 0;
	VkDebugUtilsMessengerCreateInfoEXT debugInfo;
	const VkValidationFeatureEnableEXT synchronizationValidation =
		VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
	VkValidationFeaturesEXT validationFeatures = {
		.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT,
		.pNext = &debugInfo,
		.enabledValidationFeatureCount = 1,
		.pEnabledValidationFeatures = &synchronizationValidation,
	};
	const char **enabledExtensions = nullptr;
	if (useDebugUtils) {
		if (!Vulkan_CheckDebugUtilsSupport() ||
			!Vulkan_CheckValidationFeaturesSupport()) {
			return false;
		}
		enabledExtensions = malloc(
			(glfwExtensionCount + 2) * sizeof(*enabledExtensions));
		if (!enabledExtensions) {
			return false;
		}
		for (uint32_t i = 0; i < glfwExtensionCount; ++i) {
			enabledExtensions[i] = glfwExtensions[i];
		}
		enabledExtensions[glfwExtensionCount] =
			VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
		enabledExtensions[glfwExtensionCount + 1] =
			VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME;
		createInfo.enabledExtensionCount += 2;
		createInfo.ppEnabledExtensionNames = enabledExtensions;

		Vulkan_PopulateDebugMessengerCreateInfo(&debugInfo);
		createInfo.pNext = &validationFeatures;
	}

	VkInstance instance;
	bool success =
		VULKAN_OK(vkCreateInstance(&createInfo, nullptr, &instance));
	free(enabledExtensions);
	if (!success) {
		return false;
	}
	ctx->instance = instance;
	if (useDebugUtils && !Vulkan_CreateDebugMessenger(ctx, &debugInfo)) {
		Vulkan_DestroyInstance(ctx);
		return false;
	}
	return true;
}

void Vulkan_DestroyInstance(VulkanContext *ctx)
{
	if (ctx->instance != VK_NULL_HANDLE) {
		Vulkan_DestroyDebugMessenger(ctx);
		vkDestroyInstance(ctx->instance, nullptr);
		ctx->instance = VK_NULL_HANDLE;
	}
}
