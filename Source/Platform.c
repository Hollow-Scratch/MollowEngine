#include "Platform.h"
#include <stdio.h>

GLFWwindow *window = nullptr;

bool Platform_Init(WindowSpecification *spec)
{
	if (!glfwInit()) {
		fprintf(stderr, "GLfw could not init\n");
		glfwTerminate();
		return false;
	}

	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

	GLFWmonitor *monitor = nullptr;
	int width = (int)spec->Width;
	int height = (int)spec->Height;
	if (spec->Fullscreen) {
		monitor = glfwGetPrimaryMonitor();
		const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
		if (!mode) {
			fprintf(stderr, "Could not read the primary monitor's video mode\n");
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

	return true;
}

void Platform_Update()
{
	glfwPollEvents();
}

void Platform_Shutdown()
{
	glfwDestroyWindow(window);
	glfwTerminate();
}

bool WindowShouldClose()
{
	return glfwWindowShouldClose(window);
}
