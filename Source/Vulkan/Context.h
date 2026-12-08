#ifndef HOLLOW_VULKAN_CONTEXT_HEADER
#define HOLLOW_VULKAN_CONTEXT_HEADER

#include <vulkan/vulkan.h>

typedef struct QueueFamilyIndices {
	uint32_t graphics;
	uint32_t present;
} QueueFamilyIndices;

typedef struct VulkanSwapchainImage {
	VkImageView view;
	VkFramebuffer framebuffer;
	VkCommandBuffer commands;
	VkSemaphore renderFinished;
} VulkanSwapchainImage;

typedef struct VulkanSwapchain {
	VkSwapchainKHR handle;
	VkRenderPass renderPass;
	VkPipeline pipeline;
	VkCommandPool commandPool;
	uint32_t imageCount;
	VulkanSwapchainImage *images;
	VkFormat imageFormat;
	VkExtent2D extent;
} VulkanSwapchain;

typedef struct VulkanContext {
	VkInstance instance;
	VkDebugUtilsMessengerEXT debugMessenger;
	PFN_vkDestroyDebugUtilsMessengerEXT destroyDebugMessenger;
	VkSurfaceKHR surface;
	VkPhysicalDevice physicalDevice;
	VkDevice device;

	VkQueue graphicsQueue;
	VkQueue presentQueue;
	QueueFamilyIndices queueFamilies;
	VulkanSwapchain swapchain;
} VulkanContext;

#endif
