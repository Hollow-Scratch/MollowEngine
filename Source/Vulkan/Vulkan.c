#include "Vulkan.h"
#include "../Platform.h"
#include "../Vector.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan_core.h>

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

static context vulkanContext = {0};
static context *const ctx = &vulkanContext;

static uint32_t graphicsFamily, presentFamily;
static VkPipelineLayout pipelineLayout;
static VkShaderModule vertexShader, fragmentShader;
static VkFence frameFence;
static VkSemaphore imageAvailable;

typedef struct SwapchainImage {
	VkImageView view;
	VkFramebuffer framebuffer;
	VkCommandBuffer commands;
	VkSemaphore renderFinished;
} SwapchainImage;

static struct {
	VkSwapchainKHR handle;
	VkExtent2D extent;
	VkRenderPass renderPass;
	VkPipeline pipeline;
	VkCommandPool commandPool;
	uint32_t imageCount;
	SwapchainImage *images;
} swapchain;

static bool framebufferResized;
static const uint32_t vertexCode[] = {
#include "triangle.vert.inc"
};
static const uint32_t fragmentCode[] = {
#include "triangle.frag.inc"
};

static const char *const validationLayers[] = {
	"VK_LAYER_KHRONOS_validation",
};

#define COUNTOF(arr) (sizeof(arr) / sizeof((arr)[0]))

#ifdef NDEBUG
static const bool enableValidationLayers = false;
#else
static const bool enableValidationLayers = true;
#endif

static bool vkSucceeded(VkResult result, const char *operation)
{
	if (result != VK_SUCCESS) {
		fprintf(stderr, "%s failed (VkResult %d)\n", operation, result);
		return false;
	}
	return true;
}

#define VK_OK(call) vkSucceeded((call), #call)

static bool checkValidationLayerSupport(void)
{
	uint32_t layerCount = 0;
	if (!VK_OK(vkEnumerateInstanceLayerProperties(&layerCount, nullptr)) ||
		!layerCount) {
		return false;
	}
	VECTOR_AUTO availableLayers = VECTOR_INIT(VkLayerProperties);
	VECTOR_RESIZE(&availableLayers, layerCount);
	VkLayerProperties *layers = availableLayers.data;
	if (!layers ||
		!VK_OK(vkEnumerateInstanceLayerProperties(
			&layerCount, layers))) {
		return false;
	}

	for (size_t i = 0; i < COUNTOF(validationLayers); ++i) {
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
	if (!VK_OK(vkEnumerateInstanceExtensionProperties(
		    layer, &count, NULL)) ||
		!count) {
		return false;
	}
	VECTOR_AUTO extensions = VECTOR_INIT(VkExtensionProperties);
	VECTOR_RESIZE(&extensions, count);
	VkExtensionProperties *properties = extensions.data;
	if (!properties ||
		!VK_OK(vkEnumerateInstanceExtensionProperties(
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
	const VkDebugUtilsMessengerCallbackDataEXT *data, void *)
{
	fprintf(stderr, "Vulkan %s: %s\n",
		severity == VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT
			? "error"
			: "warning",
		data->pMessage);
	return VK_FALSE;
}

static bool CreateInstance(void)
{
	VkApplicationInfo appInfo = {
		.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
		.pApplicationName = "Hollow",
		.applicationVersion = VK_MAKE_VERSION(1, 0, 0),
		.pEngineName = "HollowFramework",
		.engineVersion = VK_MAKE_VERSION(1, 0, 0),
		.apiVersion = VK_API_VERSION_1_0,
	};

	uint32_t glfwExtensionCount = 0;
	const char **glfwExtensions =
		glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
	if (!glfwExtensions) {
		fprintf(stderr,
			"GLFW could not find Vulkan surface extensions\n");
		return false;
	}
	bool useLayers =
		enableValidationLayers && checkValidationLayerSupport();
	if (enableValidationLayers && !useLayers) {
		fprintf(stderr, "Vulkan validation layer unavailable\n");
	}

	VkInstanceCreateInfo InstanceInfo = {
		.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
		.pApplicationInfo = &appInfo,
		.enabledLayerCount =
			useLayers ? (uint32_t)COUNTOF(validationLayers) : 0,
		.ppEnabledLayerNames = useLayers ? validationLayers : NULL,
		.enabledExtensionCount = glfwExtensionCount,
		.ppEnabledExtensionNames = glfwExtensions,
	};

	VkDebugUtilsMessengerCreateInfoEXT debugInfo = {
		.sType =
			VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
		.messageSeverity =
			VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
			VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
		.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
			VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
			VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
		.pfnUserCallback = debugCallback,
	};
	const char *extensions[glfwExtensionCount + 1];
	bool useDebugUtils = useLayers &&
		(supportsDebugUtils(NULL) ||
			supportsDebugUtils(validationLayers[0]));
	if (useDebugUtils) {
		memcpy(extensions, glfwExtensions,
			glfwExtensionCount * sizeof(*extensions));
		extensions[glfwExtensionCount] =
			VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
		InstanceInfo.enabledExtensionCount++;
		InstanceInfo.ppEnabledExtensionNames = extensions;
		InstanceInfo.pNext = &debugInfo;
	} else if (useLayers) {
		fprintf(stderr, "VK_EXT_debug_utils unavailable\n");
	}

	if (!VK_OK(vkCreateInstance(&InstanceInfo, NULL, &ctx->instance))) {
		ctx->instance = VK_NULL_HANDLE;
		return false;
	}
	if (useDebugUtils) {
		PFN_vkCreateDebugUtilsMessengerEXT createDebugMessenger =
			(PFN_vkCreateDebugUtilsMessengerEXT)
				vkGetInstanceProcAddr(ctx->instance,
					"vkCreateDebugUtilsMessengerEXT");
		ctx->destroyDebugMessenger =
			(PFN_vkDestroyDebugUtilsMessengerEXT)
				vkGetInstanceProcAddr(ctx->instance,
					"vkDestroyDebugUtilsMessengerEXT");
		if (!createDebugMessenger || !ctx->destroyDebugMessenger) {
			fprintf(stderr,
				"Vulkan debug messenger functions "
				"unavailable\n");
		} else if (!VK_OK(createDebugMessenger(ctx->instance,
				   &debugInfo, NULL, &ctx->debugMessenger))) {
			ctx->debugMessenger = VK_NULL_HANDLE;
		}
	}
	return true;
}

static bool supportsSwapchain(VkPhysicalDevice candidate)
{
	uint32_t count = 0;
	if (!VK_OK(vkEnumerateDeviceExtensionProperties(
		    candidate, NULL, &count, NULL)) ||
		!count) {
		return false;
	}
	VECTOR_AUTO extensions = VECTOR_INIT(VkExtensionProperties);
	VECTOR_RESIZE(&extensions, count);
	VkExtensionProperties *properties = extensions.data;
	if (!properties ||
		!VK_OK(vkEnumerateDeviceExtensionProperties(
			candidate, NULL, &count, properties))) {
		return false;
	}
	for (uint32_t i = 0; i < count; ++i) {
		if (strcmp(properties[i].extensionName,
			    VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
			return true;
		}
	}
	return false;
}

static bool findQueueFamilies(VkPhysicalDevice candidate)
{
	uint32_t count = 0;
	vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, NULL);
	VECTOR_AUTO families = VECTOR_INIT(VkQueueFamilyProperties);
	VECTOR_RESIZE(&families, count);
	VkQueueFamilyProperties *properties = families.data;
	if (!properties) {
		return false;
	}
	vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, properties);
	graphicsFamily = presentFamily = UINT32_MAX;
	for (uint32_t i = 0; i < count; ++i) {
		VkBool32 present = VK_FALSE;
		if (!VK_OK(vkGetPhysicalDeviceSurfaceSupportKHR(
			    candidate, i, ctx->surface, &present))) {
			return false;
		}
		bool graphics =
			(properties[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
		if (graphics && present) {
			graphicsFamily = presentFamily = i;
			return true;
		}
		if (graphics) {
			graphicsFamily = i;
		}
		if (present) {
			presentFamily = i;
		}
	}
	return graphicsFamily != UINT32_MAX && presentFamily != UINT32_MAX;
}

static bool createDevice(void)
{
	uint32_t count = 0;
	if (!VK_OK(vkEnumeratePhysicalDevices(ctx->instance, &count, NULL)) ||
		!count) {
		fprintf(stderr, "No Vulkan physical device available\n");
		return false;
	}
	VECTOR_AUTO devices = VECTOR_INIT(VkPhysicalDevice);
	VECTOR_RESIZE(&devices, count);
	VkPhysicalDevice *candidates = devices.data;
	if (!candidates ||
		!VK_OK(vkEnumeratePhysicalDevices(
			ctx->instance, &count, candidates))) {
		return false;
	}
	for (uint32_t i = 0; i < count; ++i) {
		if (supportsSwapchain(candidates[i]) &&
			findQueueFamilies(candidates[i])) {
			ctx->physicalDevice = candidates[i];
			break;
		}
	}
	if (!ctx->physicalDevice) {
		fprintf(stderr,
			"No Vulkan device supports graphics and presentation "
			"to this window\n");
		return false;
	}

	float priority = 1.0f;
	VkDeviceQueueCreateInfo queues[2] = {{
		.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
		.queueFamilyIndex = graphicsFamily,
		.queueCount = 1,
		.pQueuePriorities = &priority,
	}};
	queues[1] = queues[0];
	queues[1].queueFamilyIndex = presentFamily;
	const char *extension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
	VkDeviceCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
		.queueCreateInfoCount =
			graphicsFamily == presentFamily ? 1u : 2u,
		.pQueueCreateInfos = queues,
		.enabledExtensionCount = 1,
		.ppEnabledExtensionNames = &extension,
	};
	if (!VK_OK(vkCreateDevice(
		    ctx->physicalDevice, &info, NULL, &ctx->device))) {
		return false;
	}
	vkGetDeviceQueue(ctx->device, graphicsFamily, 0, &ctx->graphicsQueue);
	vkGetDeviceQueue(ctx->device, presentFamily, 0, &ctx->presentQueue);
	return true;
}

static bool createShader(
	const uint32_t *code, size_t size, VkShaderModule *shader)
{
	VkShaderModuleCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
		.codeSize = size,
		.pCode = code,
	};
	return VK_OK(vkCreateShaderModule(ctx->device, &info, NULL, shader));
}

static bool createRenderPass(VkFormat format)
{
	VkAttachmentDescription color = {
		.format = format,
		.samples = VK_SAMPLE_COUNT_1_BIT,
		.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
		.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
		.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
	};
	VkAttachmentReference attachment = {
		0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
	VkSubpassDescription subpass = {
		.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
		.colorAttachmentCount = 1,
		.pColorAttachments = &attachment,
	};
	VkSubpassDependency dependency = {
		.srcSubpass = VK_SUBPASS_EXTERNAL,
		.dstSubpass = 0,
		.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
		.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
		.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
	};
	VkRenderPassCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
		.attachmentCount = 1,
		.pAttachments = &color,
		.subpassCount = 1,
		.pSubpasses = &subpass,
		.dependencyCount = 1,
		.pDependencies = &dependency,
	};
	return VK_OK(vkCreateRenderPass(
		ctx->device, &info, NULL, &swapchain.renderPass));
}

static bool createPipeline(void)
{
	VkPipelineShaderStageCreateInfo stages[] = {
		{.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = vertexShader,
			.pName = "main"},
		{.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = fragmentShader,
			.pName = "main"},
	};
	VkPipelineVertexInputStateCreateInfo vertexInput = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
	};
	VkPipelineInputAssemblyStateCreateInfo assembly = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
	};
	VkViewport viewport = {
		.width = (float)swapchain.extent.width,
		.height = (float)swapchain.extent.height,
		.maxDepth = 1.0f,
	};
	VkRect2D scissor = {.extent = swapchain.extent};
	VkPipelineViewportStateCreateInfo viewportState = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
		.viewportCount = 1,
		.pViewports = &viewport,
		.scissorCount = 1,
		.pScissors = &scissor,
	};
	VkPipelineRasterizationStateCreateInfo raster = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
		.polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_NONE,
		.lineWidth = 1.0f,
	};
	VkPipelineMultisampleStateCreateInfo samples = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
	};
	VkPipelineColorBlendAttachmentState attachment = {
		.colorWriteMask = VK_COLOR_COMPONENT_R_BIT |
			VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
			VK_COLOR_COMPONENT_A_BIT,
	};
	VkPipelineColorBlendStateCreateInfo blend = {
		.sType =
			VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
		.attachmentCount = 1,
		.pAttachments = &attachment,
	};
	VkGraphicsPipelineCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.stageCount = COUNTOF(stages),
		.pStages = stages,
		.pVertexInputState = &vertexInput,
		.pInputAssemblyState = &assembly,
		.pViewportState = &viewportState,
		.pRasterizationState = &raster,
		.pMultisampleState = &samples,
		.pColorBlendState = &blend,
		.layout = pipelineLayout,
		.renderPass = swapchain.renderPass,
	};
	return VK_OK(vkCreateGraphicsPipelines(ctx->device, VK_NULL_HANDLE, 1,
		&info, NULL, &swapchain.pipeline));
}

static bool recordTriangle(SwapchainImage *image)
{
	VkCommandBufferAllocateInfo allocate = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = swapchain.commandPool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = 1,
	};
	if (!VK_OK(vkAllocateCommandBuffers(
		    ctx->device, &allocate, &image->commands))) {
		return false;
	}
	VkCommandBufferBeginInfo begin = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	if (!VK_OK(vkBeginCommandBuffer(image->commands, &begin))) {
		return false;
	}
	VkClearValue clear = {.color.float32 = {0.018f, 0.025f, 0.04f, 1.0f}};
	VkRenderPassBeginInfo pass = {
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
		.renderPass = swapchain.renderPass,
		.framebuffer = image->framebuffer,
		.renderArea.extent = swapchain.extent,
		.clearValueCount = 1,
		.pClearValues = &clear,
	};
	vkCmdBeginRenderPass(
		image->commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
	vkCmdBindPipeline(image->commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
		swapchain.pipeline);
	vkCmdDraw(image->commands, 3, 1, 0, 0);
	vkCmdEndRenderPass(image->commands);
	return VK_OK(vkEndCommandBuffer(image->commands));
}

static bool prepareImage(SwapchainImage *image, VkImage handle, VkFormat format)
{
	VkImageViewCreateInfo view = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.image = handle,
		.viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = format,
		.subresourceRange =
			{
				.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
				.levelCount = 1,
				.layerCount = 1,
			},
	};
	if (!VK_OK(vkCreateImageView(ctx->device, &view, NULL, &image->view))) {
		return false;
	}
	VkFramebufferCreateInfo framebuffer = {
		.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
		.renderPass = swapchain.renderPass,
		.attachmentCount = 1,
		.pAttachments = &image->view,
		.width = swapchain.extent.width,
		.height = swapchain.extent.height,
		.layers = 1,
	};
	VkSemaphoreCreateInfo semaphore = {
		.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	return VK_OK(vkCreateFramebuffer(
		       ctx->device, &framebuffer, NULL, &image->framebuffer)) &&
		VK_OK(vkCreateSemaphore(ctx->device, &semaphore, NULL,
			&image->renderFinished)) &&
		recordTriangle(image);
}

static bool prepareSwapchainImages(VkFormat format)
{
	uint32_t count = 0;
	if (!VK_OK(vkGetSwapchainImagesKHR(
		    ctx->device, swapchain.handle, &count, NULL)) ||
		!count) {
		return false;
	}
	VECTOR_AUTO handles = VECTOR_INIT(VkImage);
	VECTOR_RESIZE(&handles, count);
	VkImage *images = handles.data;
	if (!images ||
		!VK_OK(vkGetSwapchainImagesKHR(
			ctx->device, swapchain.handle, &count, images))) {
		return false;
	}
	swapchain.images = calloc(count, sizeof(*swapchain.images));
	if (!swapchain.images) {
		return false;
	}
	swapchain.imageCount = count;
	for (uint32_t i = 0; i < count; ++i) {
		if (!prepareImage(&swapchain.images[i], images[i], format)) {
			return false;
		}
	}
	return true;
}

static void destroySwapchain(void)
{
	vkDestroyCommandPool(ctx->device, swapchain.commandPool, NULL);
	for (uint32_t i = 0; i < swapchain.imageCount; ++i) {
		SwapchainImage *image = &swapchain.images[i];
		vkDestroySemaphore(ctx->device, image->renderFinished, NULL);
		vkDestroyFramebuffer(ctx->device, image->framebuffer, NULL);
		vkDestroyImageView(ctx->device, image->view, NULL);
	}
	free(swapchain.images);
	vkDestroyPipeline(ctx->device, swapchain.pipeline, NULL);
	vkDestroyRenderPass(ctx->device, swapchain.renderPass, NULL);
	vkDestroySwapchainKHR(ctx->device, swapchain.handle, NULL);
	memset(&swapchain, 0, sizeof(swapchain));
}

static bool chooseSurfaceFormat(VkSurfaceFormatKHR *format)
{
	uint32_t count = 0;
	if (!VK_OK(vkGetPhysicalDeviceSurfaceFormatsKHR(
		    ctx->physicalDevice, ctx->surface, &count, NULL)) ||
		!count) {
		return false;
	}
	VECTOR_AUTO formats = VECTOR_INIT(VkSurfaceFormatKHR);
	VECTOR_RESIZE(&formats, count);
	VkSurfaceFormatKHR *available = formats.data;
	if (!available ||
		!VK_OK(vkGetPhysicalDeviceSurfaceFormatsKHR(ctx->physicalDevice,
			ctx->surface, &count, available))) {
		return false;
	}
	*format = available[0];
	if (format->format == VK_FORMAT_UNDEFINED) {
		format->format = VK_FORMAT_B8G8R8A8_SRGB;
	}
	for (uint32_t i = 0; i < count; ++i) {
		if (available[i].format == VK_FORMAT_B8G8R8A8_SRGB &&
			available[i].colorSpace ==
				VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
			*format = available[i];
			break;
		}
	}
	return true;
}

static uint32_t clampExtent(uint32_t size, uint32_t min, uint32_t max)
{
	if (size < min) {
		return min;
	}
	return size > max ? max : size;
}

static bool recreateSwapchain(void)
{
	VkSurfaceCapabilitiesKHR caps;
	if (!VK_OK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
		    ctx->physicalDevice, ctx->surface, &caps))) {
		return false;
	}
	int width, height;
	glfwGetFramebufferSize(window, &width, &height);
	if (!width || !height || !caps.currentExtent.width ||
		!caps.currentExtent.height) {
		// Leave recreation pending until the minimized window has a
		// drawable extent.
		if (!WindowShouldClose()) {
			glfwWaitEvents();
		}
		return true;
	}
	if (swapchain.handle) {
		if (!VK_OK(vkDeviceWaitIdle(ctx->device))) {
			return false;
		}
		destroySwapchain();
	}
	VkSurfaceFormatKHR format;
	if (!chooseSurfaceFormat(&format)) {
		return false;
	}
	swapchain.extent = caps.currentExtent;
	if (swapchain.extent.width == UINT32_MAX) {
		swapchain.extent.width = clampExtent((uint32_t)width,
			caps.minImageExtent.width, caps.maxImageExtent.width);
		swapchain.extent.height = clampExtent((uint32_t)height,
			caps.minImageExtent.height, caps.maxImageExtent.height);
	}
	uint32_t imageCount = caps.minImageCount + 1;
	if (caps.maxImageCount && imageCount > caps.maxImageCount) {
		imageCount = caps.maxImageCount;
	}
	uint32_t families[] = {graphicsFamily, presentFamily};
	bool separateQueues = graphicsFamily != presentFamily;
	VkSwapchainCreateInfoKHR info = {
		.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
		.surface = ctx->surface,
		.minImageCount = imageCount,
		.imageFormat = format.format,
		.imageColorSpace = format.colorSpace,
		.imageExtent = swapchain.extent,
		.imageArrayLayers = 1,
		.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
		.imageSharingMode = separateQueues ? VK_SHARING_MODE_CONCURRENT
						   : VK_SHARING_MODE_EXCLUSIVE,
		.queueFamilyIndexCount = separateQueues ? 2u : 0u,
		.pQueueFamilyIndices = separateQueues ? families : NULL,
		.preTransform = caps.currentTransform,
		// The lowest supported bit prefers opaque when available.
		.compositeAlpha = caps.supportedCompositeAlpha &
			(0u - caps.supportedCompositeAlpha),
		.presentMode = VK_PRESENT_MODE_FIFO_KHR,
		.clipped = VK_TRUE,
	};
	VkResult result = vkCreateSwapchainKHR(
		ctx->device, &info, NULL, &swapchain.handle);
	if (result == VK_ERROR_OUT_OF_DATE_KHR) {
		return true;
	}
	if (!vkSucceeded(result, "vkCreateSwapchainKHR")) {
		return false;
	}
	VkCommandPoolCreateInfo pool = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.queueFamilyIndex = graphicsFamily,
	};
	if (!VK_OK(vkCreateCommandPool(
		    ctx->device, &pool, NULL, &swapchain.commandPool)) ||
		!createRenderPass(format.format) || !createPipeline() ||
		!prepareSwapchainImages(format.format)) {
		return false;
	}
	framebufferResized = false;
	return true;
}

static void framebufferSizeChanged(
	GLFWwindow *resizedWindow, int width, int height)
{
	(void)resizedWindow;
	(void)width;
	(void)height;
	framebufferResized = true;
}

bool initVulkan(void)
{
	if (!CreateInstance() ||
		!VK_OK(glfwCreateWindowSurface(
			ctx->instance, window, NULL, &ctx->surface)) ||
		!createDevice()) {
		return false;
	}
	VkPipelineLayoutCreateInfo layout = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	VkFenceCreateInfo fence = {
		.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
		.flags = VK_FENCE_CREATE_SIGNALED_BIT,
	};
	VkSemaphoreCreateInfo semaphore = {
		.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	if (!createShader(vertexCode, sizeof(vertexCode), &vertexShader) ||
		!createShader(
			fragmentCode, sizeof(fragmentCode), &fragmentShader) ||
		!VK_OK(vkCreatePipelineLayout(
			ctx->device, &layout, NULL, &pipelineLayout)) ||
		!VK_OK(vkCreateFence(ctx->device, &fence, NULL, &frameFence)) ||
		!VK_OK(vkCreateSemaphore(
			ctx->device, &semaphore, NULL, &imageAvailable))) {
		return false;
	}
	glfwSetFramebufferSizeCallback(window, framebufferSizeChanged);
	framebufferResized = true;
	return recreateSwapchain();
}

bool drawVulkan(void)
{
	if (framebufferResized) {
		return recreateSwapchain();
	}
	if (!VK_OK(vkWaitForFences(
		    ctx->device, 1, &frameFence, VK_TRUE, UINT64_MAX))) {
		return false;
	}
	uint32_t index;
	// Keep polling window events if the presentation engine pauses.
	const uint64_t acquireTimeoutNs = 100000000;
	VkResult acquire = vkAcquireNextImageKHR(ctx->device, swapchain.handle,
		acquireTimeoutNs, imageAvailable, VK_NULL_HANDLE, &index);
	if (acquire == VK_TIMEOUT) {
		return true;
	}
	if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
		framebufferResized = true;
		return true;
	}
	if (acquire != VK_SUBOPTIMAL_KHR &&
		!vkSucceeded(acquire, "vkAcquireNextImageKHR")) {
		return false;
	}

	// Reacquiring this image also makes its presentation semaphore safe to
	// reuse.
	SwapchainImage *image = &swapchain.images[index];
	VkPipelineStageFlags waitStage =
		VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	VkSubmitInfo submit = {
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &imageAvailable,
		.pWaitDstStageMask = &waitStage,
		.commandBufferCount = 1,
		.pCommandBuffers = &image->commands,
		.signalSemaphoreCount = 1,
		.pSignalSemaphores = &image->renderFinished,
	};
	if (!VK_OK(vkResetFences(ctx->device, 1, &frameFence)) ||
		!VK_OK(vkQueueSubmit(
			ctx->graphicsQueue, 1, &submit, frameFence))) {
		return false;
	}
	VkPresentInfoKHR present = {
		.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &image->renderFinished,
		.swapchainCount = 1,
		.pSwapchains = &swapchain.handle,
		.pImageIndices = &index,
	};
	VkResult result = vkQueuePresentKHR(ctx->presentQueue, &present);
	if (result != VK_ERROR_OUT_OF_DATE_KHR && result != VK_SUBOPTIMAL_KHR &&
		!vkSucceeded(result, "vkQueuePresentKHR")) {
		return false;
	}
	if (acquire == VK_SUBOPTIMAL_KHR || result != VK_SUCCESS) {
		framebufferResized = true;
	}
	return true;
}

void cleanVulkan(void)
{
	if (ctx->device) {
		vkDeviceWaitIdle(ctx->device);
		destroySwapchain();
		vkDestroySemaphore(ctx->device, imageAvailable, NULL);
		vkDestroyFence(ctx->device, frameFence, NULL);
		vkDestroyPipelineLayout(ctx->device, pipelineLayout, NULL);
		vkDestroyShaderModule(ctx->device, vertexShader, NULL);
		vkDestroyShaderModule(ctx->device, fragmentShader, NULL);
		vkDestroyDevice(ctx->device, NULL);
		imageAvailable = VK_NULL_HANDLE;
		frameFence = VK_NULL_HANDLE;
		pipelineLayout = VK_NULL_HANDLE;
		vertexShader = fragmentShader = VK_NULL_HANDLE;
	}
	if (ctx->instance != VK_NULL_HANDLE) {
		vkDestroySurfaceKHR(ctx->instance, ctx->surface, NULL);
		if (ctx->debugMessenger) {
			ctx->destroyDebugMessenger(
				ctx->instance, ctx->debugMessenger, NULL);
		}
		vkDestroyInstance(ctx->instance, NULL);
	}
	*ctx = (context){0};
}
