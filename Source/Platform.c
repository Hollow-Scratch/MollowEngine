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

	window = glfwCreateWindow(
		spec->Width, spec->Height, spec->Title, nullptr, nullptr);

	glfwMakeContextCurrent(window);

	return true;
}

void Platform_Update()
{
	glfwPollEvents();
	glfwSwapBuffers(window);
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
