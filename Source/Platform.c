#include "Platform.h"
#include <stdio.h>

GLFWwindow *window = nullptr;
static bool framebufferResized;

static void framebuffer_size_callback(GLFWwindow *, int, int)
{
	framebufferResized = true;
}

static void glfw_error_callback(int error, const char *description)
{
	fprintf(stderr, "[GLFW] Error %d: %s\n", error, description);
}

bool Platform_Init(WindowSpecification *spec)
{
	glfwSetErrorCallback(glfw_error_callback);
	glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);

	if (!glfwInit()) {
		fprintf(stderr, "GLfw could not init\n");
		glfwTerminate();
		return false;
	}

	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

	GLFWmonitor *monitor = nullptr;
	int width = (int)spec->Width;
	int height = (int)spec->Height;
	if (spec->Fullscreen) {
		monitor = glfwGetPrimaryMonitor();
		const GLFWvidmode *mode =
			monitor ? glfwGetVideoMode(monitor) : nullptr;
		if (!mode) {
			fprintf(stderr,
				"Could not read the primary monitor's video "
				"mode\n");
			glfwTerminate();
			return false;
		}
		width = mode->width;
		height = mode->height;
		glfwWindowHint(GLFW_RED_BITS, mode->redBits);
		glfwWindowHint(GLFW_GREEN_BITS, mode->greenBits);
		glfwWindowHint(GLFW_BLUE_BITS, mode->blueBits);
		glfwWindowHint(GLFW_REFRESH_RATE, mode->refreshRate);
	}
	window = glfwCreateWindow(width, height, spec->Title, monitor, nullptr);

	if (!window) {
		fprintf(stderr, "Could not create the GLFW window\n");
		glfwTerminate();
		return false;
	}

	glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
	framebufferResized = true;
	return true;
}

void Platform_Update()
{
	glfwPollEvents();
}

void Platform_WaitEvents()
{
	glfwWaitEventsTimeout(0.1);
}

void Platform_GetFramebufferSize(int *width, int *height)
{
	glfwGetFramebufferSize(window, width, height);
	if (glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
		*width = *height = 0;
	}
}

bool Platform_ConsumeFramebufferResize()
{
	bool resized = framebufferResized;
	framebufferResized = false;
	return resized;
}

void Platform_Shutdown()
{
	glfwDestroyWindow(window);
	window = nullptr;
	glfwTerminate();
}

bool WindowShouldClose()
{
	return glfwWindowShouldClose(window);
}
