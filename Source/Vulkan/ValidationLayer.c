#include "ValidationLayer.h"
#include "Debug.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const validationLayer = "VK_LAYER_KHRONOS_validation";

#ifdef NDEBUG
static const bool enableValidationLayers = false;
#else
static const bool enableValidationLayers = true;
#endif

static bool checkValidationLayerSupport(void)
{
	uint32_t count;
	VkResult result;
	do {
		if (!VULKAN_OK(vkEnumerateInstanceLayerProperties(
			    &count, nullptr)) ||
			!count) {
			return false;
		}
		VkLayerProperties *layers = calloc(count, sizeof(*layers));
		if (!layers) {
			return false;
		}
		result = vkEnumerateInstanceLayerProperties(&count, layers);
		if (result == VK_SUCCESS || result == VK_INCOMPLETE) {
			for (uint32_t i = 0; i < count; ++i) {
				if (strcmp(layers[i].layerName,
					    validationLayer) == 0) {
					free(layers);
					return true;
				}
			}
		}
		free(layers);
	} while (result == VK_INCOMPLETE);
	Vulkan_ResultSucceeded(result, "vkEnumerateInstanceLayerProperties");
	return false;
}

static bool supportsInstanceExtension(const char *layer, const char *extension)
{
	uint32_t count;
	VkResult result;
	do {
		if (!VULKAN_OK(vkEnumerateInstanceExtensionProperties(
			    layer, &count, nullptr)) ||
			!count) {
			return false;
		}
		VkExtensionProperties *properties =
			calloc(count, sizeof(*properties));
		if (!properties) {
			return false;
		}
		result = vkEnumerateInstanceExtensionProperties(
			layer, &count, properties);
		if (result == VK_SUCCESS || result == VK_INCOMPLETE) {
			for (uint32_t i = 0; i < count; ++i) {
				if (strcmp(properties[i].extensionName,
					    extension) == 0) {
					free(properties);
					return true;
				}
			}
		}
		free(properties);
	} while (result == VK_INCOMPLETE);
	Vulkan_ResultSucceeded(
		result, "vkEnumerateInstanceExtensionProperties");
	return false;
}

static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
	VkDebugUtilsMessageSeverityFlagBitsEXT severity,
	VkDebugUtilsMessageTypeFlagsEXT,
	const VkDebugUtilsMessengerCallbackDataEXT *data, void *)
{
	const char *level;

	switch (severity) {
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT:
		level = "verbose";
		break;

	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
		level = "info";
		break;

	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
		level = "warning";
		break;

	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
		level = "error";
		break;

	default:
		level = "unknown";
		break;
	}

	fprintf(stderr, "Vulkan %s: %s\n", level, data->pMessage);

	return VK_FALSE;
}

bool Vulkan_InitValidationLayers(VkInstanceCreateInfo *createInfo)
{
	if (!enableValidationLayers) {
		return true;
	}
	if (!checkValidationLayerSupport()) {
		fprintf(stderr, "Validation layers are not supported\n");
		return false;
	}

	createInfo->enabledLayerCount = 1;
	createInfo->ppEnabledLayerNames = &validationLayer;
	return true;
}

bool Vulkan_CheckDebugUtilsSupport(void)
{
	if (!supportsInstanceExtension(
		    nullptr, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) &&
		!supportsInstanceExtension(
			validationLayer, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
		fprintf(stderr, "VK_EXT_debug_utils is not supported\n");
		return false;
	}

	return true;
}

bool Vulkan_CheckValidationFeaturesSupport(void)
{
	if (!supportsInstanceExtension(validationLayer,
		    VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME)) {
		fprintf(stderr,
			"VK_EXT_validation_features is not supported\n");
		return false;
	}
	return true;
}

void Vulkan_PopulateDebugMessengerCreateInfo(
	VkDebugUtilsMessengerCreateInfoEXT *createInfo)
{
	*createInfo = (VkDebugUtilsMessengerCreateInfoEXT){
		.sType =
			VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
		.messageSeverity =
			VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
			VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
			VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
			VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
		.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
			VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
			VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
		.pfnUserCallback = debugCallback,
	};
}

bool Vulkan_CreateDebugMessenger(VulkanContext *ctx,
	const VkDebugUtilsMessengerCreateInfoEXT *createInfo)
{
	PFN_vkCreateDebugUtilsMessengerEXT createMessenger =
		(PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
			ctx->instance, "vkCreateDebugUtilsMessengerEXT");
	PFN_vkDestroyDebugUtilsMessengerEXT destroyMessenger =
		(PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
			ctx->instance, "vkDestroyDebugUtilsMessengerEXT");
	if (!createMessenger || !destroyMessenger) {
		fprintf(stderr,
			"Vulkan debug messenger functions unavailable\n");
		return false;
	}

	VkDebugUtilsMessengerEXT messenger;
	if (!VULKAN_OK(createMessenger(
		    ctx->instance, createInfo, nullptr, &messenger))) {
		return false;
	}
	ctx->debugMessenger = messenger;
	ctx->destroyDebugMessenger = destroyMessenger;
	return true;
}

void Vulkan_DestroyDebugMessenger(VulkanContext *ctx)
{
	if (ctx->debugMessenger != VK_NULL_HANDLE) {
		ctx->destroyDebugMessenger(
			ctx->instance, ctx->debugMessenger, nullptr);
		ctx->debugMessenger = VK_NULL_HANDLE;
		ctx->destroyDebugMessenger = nullptr;
	}
}
