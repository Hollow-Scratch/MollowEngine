#include "ValidationLayer.h"
#include "Debug.h"
#include "../Vector.h"

#include <stdio.h>
#include <string.h>

static const char *const validationLayers[] = {
    "VK_LAYER_KHRONOS_validation"
};

#ifdef NDEBUG
static const bool enableValidationLayers = false;
#else
static const bool enableValidationLayers = true;
#endif

static bool checkValidationLayerSupport(void)
{
    uint32_t layerCount = 0;

    if (!VULKAN_OK(vkEnumerateInstanceLayerProperties(
            &layerCount, nullptr)) || !layerCount) {
        return false;
    }

    VECTOR_AUTO availableLayers = VECTOR_INIT(VkLayerProperties);
    VECTOR_RESIZE(&availableLayers, layerCount);

    VkLayerProperties *layers = availableLayers.data;

    if (!layers ||
        !VULKAN_OK(vkEnumerateInstanceLayerProperties(
            &layerCount, layers))) {
        return false;
    }

    for (size_t i = 0; i < VULKAN_COUNT_OF(validationLayers); ++i) {
        uint32_t j = 0;

        while (j < layerCount &&
            strcmp(layers[j].layerName, validationLayers[i]) != 0) {
            ++j;
        }

        if (j == layerCount) {
            return false;
        }
    }

    return true;
}

static bool supportsDebugUtils(const char *layer)
{
    uint32_t count = 0;

    if (!VULKAN_OK(vkEnumerateInstanceExtensionProperties(
            layer, &count, nullptr)) || !count) {
        return false;
    }

    VECTOR_AUTO extensions = VECTOR_INIT(VkExtensionProperties);
    VECTOR_RESIZE(&extensions, count);

    VkExtensionProperties *properties = extensions.data;

    if (!properties ||
        !VULKAN_OK(vkEnumerateInstanceExtensionProperties(
            layer, &count, properties))) {
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        if (strcmp(properties[i].extensionName,
                VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
            return true;
        }
    }

    return false;
}

static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT *data,
    void *)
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

void Vulkan_InitValidationLayers(VkInstanceCreateInfo *createInfo)
{
    if (!enableValidationLayers) {
        return;
    }
    if (!checkValidationLayerSupport()) {
        fprintf(stderr, "Validation layers are not supported\n");
        return;
    }

    createInfo->enabledLayerCount = VULKAN_COUNT_OF(validationLayers);
    createInfo->ppEnabledLayerNames = validationLayers;
}

bool Vulkan_CheckDebugUtilsSupport(void)
{
    if (!supportsDebugUtils(nullptr) &&
        !supportsDebugUtils(validationLayers[0])) {
        fprintf(stderr, "VK_EXT_debug_utils is not supported\n");
        return false;
    }

    return true;
}

void Vulkan_PopulateDebugMessengerCreateInfo(
    VkDebugUtilsMessengerCreateInfoEXT *createInfo)
{
    *createInfo = (VkDebugUtilsMessengerCreateInfoEXT) {
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType =
            VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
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
        fprintf(stderr, "Vulkan debug messenger functions unavailable\n");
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
        ctx->destroyDebugMessenger(ctx->instance, ctx->debugMessenger, nullptr);
        ctx->debugMessenger = VK_NULL_HANDLE;
        ctx->destroyDebugMessenger = nullptr;
    }
}
