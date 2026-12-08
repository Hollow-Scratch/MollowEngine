cmake_minimum_required(VERSION 3.21)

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
	Source/Vulkan/Instance.c
	Source/Vulkan/Surface.c
	Source/Vulkan/Swapchain.c
	Source/Vulkan/image_view.c
	Source/Vulkan/ValidationLayer.c
	Source/Vulkan/Device.c
	Source/Vulkan/Debug.c
)

find_package(Vulkan REQUIRED)

if(NOT TARGET Vulkan::glslc)
	message(FATAL_ERROR "Building the triangle shaders requires the Vulkan SDK's glslc.")
endif()

set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/Shaders")
foreach(shader triangle.vert triangle.frag)
	set(source "${CMAKE_CURRENT_SOURCE_DIR}/Shaders/${shader}")
	set(output "${shader_dir}/${shader}.inc")
	add_custom_command(OUTPUT "${output}"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${shader_dir}"
		COMMAND Vulkan::glslc --target-env=vulkan1.0 -mfmt=num "${source}" -o "${output}"
		DEPENDS "${source}"
		VERBATIM
	)
	target_sources(Game PRIVATE "${output}")
endforeach()
target_include_directories(Game PRIVATE "${shader_dir}")

target_link_directories(Game PRIVATE
	${CMAKE_SOURCE_DIR}/Source
)


if(CMAKE_BUILD_TYPE STREQUAL "Debug")
	target_compile_options(Game PRIVATE
								-g3
								-O0
								-Wall
								-Wextra
								-Wpedantic
								-Wshadow
								-Wformat=2
								-fno-omit-frame-pointer
								-fsanitize=address,undefined
				)

	# This is the missing piece that links libasan and libubsan:
	target_link_options(Game PRIVATE
								-fsanitize=address,undefined
				)
endif()


target_link_libraries(Game PRIVATE
	glfw
	Vulkan::Vulkan
)
