#ifndef HOLLOW_VULKAN_CONTEXT_HEADER
#define HOLLOW_VULKAN_CONTEXT_HEADER

#include <vulkan/vulkan_core.h>
#include <vulkan/vulkan.h>

typedef struct {
	VkInstance instance;
	VkDebugUtilsMessengerEXT debugMessenger;
	PFN_vkDestroyDebugUtilsMessengerEXT destroyDebugMessenger;
	VkSurfaceKHR surface;
	VkPhysicalDevice physicalDevice;
	VkDevice device;

	VkQueue graphicsQueue;
	VkQueue presentQueue;
} context;
#endif
