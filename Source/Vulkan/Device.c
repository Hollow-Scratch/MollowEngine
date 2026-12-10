
#include "Device.h"
#include "../Vector.h"
#include "Debug.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const requiredExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;

static bool checkDeviceFeatures(VkPhysicalDevice device)
{
	VkPhysicalDeviceProperties properties;
	vkGetPhysicalDeviceProperties(device, &properties);

	if (properties.apiVersion < VK_API_VERSION_1_3) {
		return false;
	}

	VkPhysicalDeviceVulkan13Features features13 = {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
	};

	VkPhysicalDeviceFeatures2 features = {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
		.pNext = &features13,
	};

	vkGetPhysicalDeviceFeatures2(device, &features);

	return features13.dynamicRendering && features13.synchronization2;
}

static bool checkDeviceExtension(VkPhysicalDevice device, bool *supported)
{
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

		VkExtensionProperties *properties =
			calloc(count, sizeof(*properties));

		if (!properties) {
			fprintf(stderr,
				"Could not allocate device extension list\n");
			return false;
		}

		result = vkEnumerateDeviceExtensionProperties(
			device, nullptr, &count, properties);

		if (result == VK_SUCCESS) {
			for (uint32_t i = 0; i < count; ++i) {
				if (strcmp(properties[i].extensionName,
					    requiredExtension) == 0) {
					*supported = true;
					break;
				}
			}
		}

		free(properties);

	} while (result == VK_INCOMPLETE);

	return Vulkan_ResultSucceeded(
		result, "vkEnumerateDeviceExtensionProperties");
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

	VkQueueFamilyProperties *properties =
		calloc(count, sizeof(*properties));

	if (!properties) {
		fprintf(stderr, "Could not allocate Vulkan queue families\n");
		return false;
	}

	vkGetPhysicalDeviceQueueFamilyProperties(device, &count, properties);

	for (uint32_t i = 0; i < count; ++i) {
		if (!properties[i].queueCount) {
			continue;
		}

		bool graphics =
			properties[i].queueFlags & VK_QUEUE_GRAPHICS_BIT;

		VkBool32 present = VK_FALSE;

		if (!VULKAN_OK(vkGetPhysicalDeviceSurfaceSupportKHR(
			    device, i, surface, &present))) {
			free(properties);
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

	free(properties);

	return true;
}

bool Vulkan_SelectPhysicalDevice(VulkanContext *ctx)
{
	if (!ctx || ctx->instance == VK_NULL_HANDLE ||
		ctx->surface == VK_NULL_HANDLE) {
		return false;
	}

	vector devices = VECTOR_INIT(VkPhysicalDevice);

	bool selected = false;
	uint32_t count;
	VkResult result;

	do {
		if (!VULKAN_OK(vkEnumeratePhysicalDevices(
			    ctx->instance, &count, nullptr))) {
			goto done;
		}

		if (!count) {
			fprintf(stderr,
				"No Vulkan physical device available\n");
			goto done;
		}

		if (!vector_resize(&devices, count)) {
			fprintf(stderr,
				"Could not allocate physical device list\n");
			goto done;
		}

		result = vkEnumeratePhysicalDevices(
			ctx->instance, &count, devices.data);

	} while (result == VK_INCOMPLETE);

	if (!Vulkan_ResultSucceeded(result, "vkEnumeratePhysicalDevices")) {
		goto done;
	}

	const VkPhysicalDevice *candidates = devices.data;

	for (uint32_t i = 0; i < count; ++i) {
		if (!checkDeviceFeatures(candidates[i])) {
			continue;
		}

		bool supported;

		if (!checkDeviceExtension(candidates[i], &supported)) {
			goto done;
		}

		if (!supported) {
			continue;
		}

		QueueFamilyIndices indices;

		if (!findQueueFamilies(candidates[i], ctx->surface, &indices)) {
			goto done;
		}

		if (indices.graphics != UINT32_MAX &&
			indices.present != UINT32_MAX) {
			ctx->physicalDevice = candidates[i];
			ctx->queueFamilies = indices;

			selected = true;
			goto done;
		}
	}

	fprintf(stderr, "No suitable Vulkan 1.3 physical device found\n");

done:
	vector_free(&devices);
	return selected;
}

bool Vulkan_CreateLogicalDevice(VulkanContext *ctx)
{
	if (!ctx || ctx->physicalDevice == VK_NULL_HANDLE) {
		return false;
	}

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

	VkPhysicalDeviceVulkan13Features features13 = {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
		.dynamicRendering = VK_TRUE,
		.synchronization2 = VK_TRUE,
	};

	VkDeviceCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
		.pNext = &features13,
		.queueCreateInfoCount = queueCount,
		.pQueueCreateInfos = queues,
		.enabledExtensionCount = 1,
		.ppEnabledExtensionNames = &requiredExtension,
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
	if (!ctx) {
		return;
	}

	if (ctx->device != VK_NULL_HANDLE) {
		vkDestroyDevice(ctx->device, nullptr);

		ctx->device = VK_NULL_HANDLE;
		ctx->graphicsQueue = VK_NULL_HANDLE;
		ctx->presentQueue = VK_NULL_HANDLE;
	}
}
