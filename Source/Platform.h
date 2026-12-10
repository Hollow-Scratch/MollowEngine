#ifndef HOLLOWFRAMEWORK_PLATFORM_HEADER
#define HOLLOWFRAMEWORK_PLATFORM_HEADER

#define GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <stdint.h>

extern GLFWwindow *window;

typedef struct WindowSpecification {
	uint32_t Width;
	uint32_t Height;
	const char *Title;
	bool Fullscreen;
} WindowSpecification;

bool Platform_Init(WindowSpecification *spec);
void Platform_Update();
void Platform_WaitEvents();
void Platform_GetFramebufferSize(int *width, int *height);
bool Platform_ConsumeFramebufferResize();
void Platform_Shutdown();

bool WindowShouldClose();
#endif // !
