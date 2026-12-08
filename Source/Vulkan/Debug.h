#ifndef HOLLOW_VULKAN_DEBUG_HEADER
#define HOLLOW_VULKAN_DEBUG_HEADER

#include <stdbool.h>
#include <vulkan/vulkan.h>

bool vkSucceeded(VkResult result, const char *operation);

#define VK_OK(call) vkSucceeded((call), #call)

#endif
