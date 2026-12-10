#include "Game.h"
#include "Platform.h"
#include "Vulkan/Vulkan.h"
#include <stdint.h>

bool Running = true;
int main()
{

	WindowSpecification spec = {.Title = "HollowBelt", .Fullscreen = true};

	if (!Platform_Init(&spec)) {
		return -1;
	}

	GAME_INIT();

	bool renderOk = Vulkan_Init();

	while (renderOk && Running && !WindowShouldClose()) {
		Platform_Update();
		if (WindowShouldClose()) {
			break;
		}
		GAME_UPDATE(0.0016);
		renderOk = Vulkan_Draw();
	}
	GAME_SHUTDOWN();
	Vulkan_Shutdown();
	Platform_Shutdown();
	return renderOk ? 0 : -1;
}
