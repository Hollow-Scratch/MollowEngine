#include "Device.h"
#include "../Vector.h"
#include "Debug.h"

#include <stdio.h>
#include <string.h>

static const char *const requiredExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;

static bool checkDeviceExtension(VkPhysicalDevice device, bool *supported)
{
	VECTOR_AUTO extensions = VECTOR_INIT(VkExtensionProperties);
	uint32_t count;
	VkResult result;
	*supported = false;
	do {
		if (!VULKAN_OK(vkEnumerateDeviceExtensionProperties(
			    device, nullptr, &count, nullptr))) {
			return false;
		}
		if (!count) {
			return true;
		}
		if (!VECTOR_RESIZE(&extensions, count)) {
			fprintf(stderr,
				"Could not allocate device extension list\n");
			return false;
		}
		result = vkEnumerateDeviceExtensionProperties(
			device, nullptr, &count, extensions.data);
	} while (result == VK_INCOMPLETE);
	if (!Vulkan_ResultSucceeded(
		    result, "vkEnumerateDeviceExtensionProperties")) {
		return false;
	}

	const VkExtensionProperties *properties = extensions.data;
	for (uint32_t i = 0; i < count; ++i) {
		if (strcmp(properties[i].extensionName, requiredExtension) ==
			0) {
			*supported = true;
			break;
		}
	}
	return true;
}

static bool findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface,
	QueueFamilyIndices *indices)
{
	*indices = (QueueFamilyIndices){
		.graphics = UINT32_MAX,
		.present = UINT32_MAX,
	};
	uint32_t count;
	vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
	if (!count) {
		return true;
	}
	VECTOR_AUTO families = VECTOR_INIT(VkQueueFamilyProperties);
	if (!VECTOR_RESIZE(&families, count)) {
		fprintf(stderr, "Could not allocate Vulkan queue families\n");
		return false;
	}
	vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data);

	const VkQueueFamilyProperties *properties = families.data;
	for (uint32_t i = 0; i < count; ++i) {
		if (!properties[i].queueCount) {
			continue;
		}
		bool graphics =
			properties[i].queueFlags & VK_QUEUE_GRAPHICS_BIT;
		VkBool32 present = VK_FALSE;
		if (!VULKAN_OK(vkGetPhysicalDeviceSurfaceSupportKHR(
			    device, i, surface, &present))) {
			return false;
		}
		if (graphics) {
			indices->graphics = i;
		}
		if (present) {
			indices->present = i;
		}
		if (graphics && present) {
			break;
		}
	}
	return true;
}

bool Vulkan_SelectPhysicalDevice(VulkanContext *ctx)
{
	if (!ctx || ctx->instance == VK_NULL_HANDLE ||
		ctx->surface == VK_NULL_HANDLE) {
		return false;
	}
	VECTOR_AUTO devices = VECTOR_INIT(VkPhysicalDevice);
	uint32_t count;
	VkResult result;
	do {
		if (!VULKAN_OK(vkEnumeratePhysicalDevices(
			    ctx->instance, &count, nullptr))) {
			return false;
		}
		if (!count) {
			fprintf(stderr,
				"No Vulkan physical device available\n");
			return false;
		}
		if (!VECTOR_RESIZE(&devices, count)) {
			fprintf(stderr,
				"Could not allocate physical device list\n");
			return false;
		}
		result = vkEnumeratePhysicalDevices(
			ctx->instance, &count, devices.data);
	} while (result == VK_INCOMPLETE);
	if (!Vulkan_ResultSucceeded(result, "vkEnumeratePhysicalDevices")) {
		return false;
	}

	const VkPhysicalDevice *candidates = devices.data;
	for (uint32_t i = 0; i < count; ++i) {
		bool supported;
		if (!checkDeviceExtension(candidates[i], &supported)) {
			return false;
		}
		if (!supported) {
			continue;
		}
		QueueFamilyIndices indices;
		if (!findQueueFamilies(candidates[i], ctx->surface, &indices)) {
			return false;
		}
		if (indices.graphics != UINT32_MAX &&
			indices.present != UINT32_MAX) {
			ctx->physicalDevice = candidates[i];
			ctx->queueFamilies = indices;
			return true;
		}
	}
	fprintf(stderr,
		"No Vulkan device supports %s, graphics and presentation to "
		"this window\n",
		requiredExtension);
	return false;
}

bool Vulkan_CreateLogicalDevice(VulkanContext *ctx)
{
	const QueueFamilyIndices indices = ctx->queueFamilies;
	const float priority = 1.0f;
	VkDeviceQueueCreateInfo queues[2] = {{
		.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
		.queueFamilyIndex = indices.graphics,
		.queueCount = 1,
		.pQueuePriorities = &priority,
	}};
	uint32_t queueCount = 1;
	if (indices.graphics != indices.present) {
		queues[1] = queues[0];
		queues[1].queueFamilyIndex = indices.present;
		queueCount = 2;
	}
	// The triangle shaders and pipeline require no optional core features.
	const VkPhysicalDeviceFeatures features = {};
	VkDeviceCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
		.queueCreateInfoCount = queueCount,
		.pQueueCreateInfos = queues,
		.enabledExtensionCount = 1,
		.ppEnabledExtensionNames = &requiredExtension,
		.pEnabledFeatures = &features,
	};
	VkDevice device;
	if (!VULKAN_OK(vkCreateDevice(
		    ctx->physicalDevice, &info, nullptr, &device))) {
		return false;
	}
	ctx->device = device;
	vkGetDeviceQueue(device, indices.graphics, 0, &ctx->graphicsQueue);
	vkGetDeviceQueue(device, indices.present, 0, &ctx->presentQueue);
	return true;
}

void Vulkan_DestroyLogicalDevice(VulkanContext *ctx)
{
	if (ctx->device != VK_NULL_HANDLE) {
		vkDestroyDevice(ctx->device, nullptr);
		ctx->device = VK_NULL_HANDLE;
		ctx->graphicsQueue = VK_NULL_HANDLE;
		ctx->presentQueue = VK_NULL_HANDLE;
	}
}
