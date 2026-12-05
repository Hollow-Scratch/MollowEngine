#include "Vulkan.h"
#include "../Vector.h"
#include "GLFW/glfw3.h"
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>
#include <vulkan/vulkan_core.h>

static VkInstance instance = VK_NULL_HANDLE;

#ifdef NDEBUG
const bool enableValidationLayers = false;
#else
const bool enableValidationLayers = true;
#endif

void initVulkan()
{
	VECTOR_AUTO validationLayers = VECTOR_INIT(const char *);

	VECTOR_APPEND(
		&validationLayers, const char *, "VK_LAYER_KHRONOS_validation");

	VkApplicationInfo appInfo = {0};
	appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	appInfo.pApplicationName = "Hello Triangle";
	appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
	appInfo.pEngineName = "No Engine";
	appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
	appInfo.apiVersion = VK_API_VERSION_1_0;

	VkInstanceCreateInfo createInfo = {0};
	createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	createInfo.pApplicationInfo = &appInfo;

	uint32_t glfwEntensionCount = 0;
	const char **glfwExtension;

	glfwExtension = glfwGetRequiredInstanceExtensions(&glfwEntensionCount);

	createInfo.enabledExtensionCount = glfwEntensionCount;
	createInfo.ppEnabledExtensionNames = glfwExtension;
	createInfo.enabledLayerCount = (uint32_t)validationLayers.lenght;
	createInfo.ppEnabledLayerNames = validationLayers.data;
	if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS) {
		fprintf(stderr, "vkCreateInstance failed \n");
	};
}

void cleanVulkan()
{
	if (instance != VK_NULL_HANDLE) {

		vkDestroyInstance(instance, nullptr);
	}
}
