#include <stdint.h>
#include <stdio.h>

#include "Platform.h"

bool Running = true;
int main()
{

	WindowSpecification spec = {
		.Width = 1920, .Height = 1080, .Title = "HollowBelt"};

	if (!Platform_Init(&spec)) {
		return -1;
	}

	while (Running && !WindowShouldClose()) {
		Platform_Update();
	}

	Platform_Shutdown();
	return 0;
}
