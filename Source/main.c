#include "Game.h"
#include "Platform.h"
#include "Vulkan/Vulkan.h"
#include <stdint.h>

bool Running = true;
int main()
{

	WindowSpecification spec = {
		.Width = 1920, .Height = 1080, .Title = "HollowBelt"};

	if (!Platform_Init(&spec)) {
		return -1;
	}

	GAME_INIT();

	initVulkan();

	while (Running && !WindowShouldClose()) {
		Platform_Update();
		GAME_UPDATE(0.0016);
	}
	GAME_SHUTDOWN();
	cleanVulkan();
	Platform_Shutdown();
	return 0;
}
