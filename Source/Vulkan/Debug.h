#ifndef HOLLOW_VULKAN_DEBUG_HEADER
#define HOLLOW_VULKAN_DEBUG_HEADER

#include <stdbool.h>
#include <vulkan/vulkan.h>

bool Vulkan_ResultSucceeded(VkResult result, const char *operation);

#define VULKAN_OK(call) Vulkan_ResultSucceeded((call), #call)
#define VULKAN_COUNT_OF(arr) (sizeof(arr) / sizeof((arr)[0]))

#endif
