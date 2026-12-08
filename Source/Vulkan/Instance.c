#include "Instance.h"
#include "../Platform.h"
#include <vulkan/vulkan_core.h>

void createInstance(context *ctx)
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

    VkInstanceCreateInfo createInfo = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &appInfo,
        .enabledExtensionCount = glfwExtensionCount,
        .ppEnabledExtensionNames = glfwExtensions,
	.enabledLayerCount = 0,
    };

    VkResult result = vkCreateInstance(&createInfo, nullptr, &ctx->instance);
}

void createDestroy(context *ctx)
{
	vkDestroyInstance(ctx->instance, nullptr);
}
