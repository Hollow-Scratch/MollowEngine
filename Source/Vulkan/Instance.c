#include "Instance.h"
#include "Debug.h"
#include "ValidationLayer.h"
#include "../Platform.h"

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
        .apiVersion = VK_API_VERSION_1_0,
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
    Vulkan_InitValidationLayers(&createInfo);

    bool useDebugUtils =
        createInfo.enabledLayerCount && Vulkan_CheckDebugUtilsSupport();
    VkDebugUtilsMessengerCreateInfoEXT debugInfo;
    const char **enabledExtensions = nullptr;
    if (useDebugUtils) {
        enabledExtensions =
            malloc((glfwExtensionCount + 1) * sizeof(*enabledExtensions));
        if (!enabledExtensions) {
            return false;
        }
        for (uint32_t i = 0; i < glfwExtensionCount; ++i) {
            enabledExtensions[i] = glfwExtensions[i];
        }
        enabledExtensions[glfwExtensionCount] =
            VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
        createInfo.enabledExtensionCount++;
        createInfo.ppEnabledExtensionNames = enabledExtensions;

        Vulkan_PopulateDebugMessengerCreateInfo(&debugInfo);
        createInfo.pNext = &debugInfo;
    }

    VkInstance instance;
    bool success = VULKAN_OK(vkCreateInstance(&createInfo, nullptr, &instance));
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
