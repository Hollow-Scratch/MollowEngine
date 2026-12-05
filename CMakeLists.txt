cmake_minimum_required(VERSION 3.20)

project(
	HOLLOW
	VERSION 0.1.0
	LANGUAGES C
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_subdirectory(external/glfw)

add_executable(
	Game
	Source/Game.c

	Source/main.c
	Source/Platform.c
	Source/Vector.c

	Source/Vulkan/Vulkan.c
)

find_package(Vulkan REQUIRED)

target_link_directories(Game PRIVATE
	${CMAKE_SOURCE_DIR}/Source
)

target_link_libraries(Game PRIVATE
	glfw
	Vulkan::Vulkan
)
