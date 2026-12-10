cmake_minimum_required(VERSION 3.23)

project(
	HOLLOW
	VERSION 0.1.0
	LANGUAGES C
)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# GLFW configuration
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

# Platform backends
set(GLFW_BUILD_X11 OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND ON CACHE BOOL "" FORCE)

# Build GLFW as a static library
set(GLFW_LIBRARY_TYPE STATIC CACHE STRING "" FORCE)

add_subdirectory(external/glfw EXCLUDE_FROM_ALL)

set(engine_sources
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
	Source/Vulkan/Command.c
	Source/Vulkan/Memory.c
	Source/Vulkan/Buffer.c
	Source/Vulkan/Pipeline.c
	Source/Vulkan/Mesh.c
	Source/Vulkan/Image.c
	Source/Vulkan/Renderer.c
)

set(extra
	Source/ThirdParty/stb_image.c
)

add_executable(Game Source/Game.c Source/main.c ${extra} ${engine_sources})


find_package(Vulkan 1.3 REQUIRED)

if(NOT TARGET Vulkan::glslc)
	message(FATAL_ERROR "Building the triangle shaders requires the Vulkan SDK's glslc.")
endif()

set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/Shaders")
foreach(shader triangle.vert triangle.frag)
	set(source "${CMAKE_CURRENT_SOURCE_DIR}/Shaders/${shader}")
	set(output "${shader_dir}/${shader}.spv")
	add_custom_command(OUTPUT "${output}"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${shader_dir}"
		COMMAND Vulkan::glslc --target-env=vulkan1.3 "${source}" -o "${output}"
		DEPENDS "${source}"
		VERBATIM
	)
	target_sources(Game PRIVATE "${output}")
	list(APPEND shader_outputs "${output}")
endforeach()
target_compile_options(Game PRIVATE "--embed-dir=${shader_dir}")

target_link_directories(Game PRIVATE
	${CMAKE_SOURCE_DIR}/Source
)


if(CMAKE_BUILD_TYPE STREQUAL "Debug")
	# Keep debug information and the Nix shell's _FORTIFY_SOURCE checks.
	target_compile_options(Game PRIVATE
		-g3
		-Og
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

target_include_directories(Game SYSTEM PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/external/stb
)

target_link_libraries(Game PRIVATE
	glfw
	Vulkan::Vulkan
	m
)

option(MOLLOW_BUILD_RENDERER_TESTS "Build the interactive Wayland renderer test" OFF)
if(MOLLOW_BUILD_RENDERER_TESTS)
	enable_testing()
	add_executable(RendererTest Tests/Renderer.c ${engine_sources} ${shader_outputs})
	target_include_directories(RendererTest PRIVATE Source)
	target_link_libraries(RendererTest PRIVATE glfw Vulkan::Vulkan)
	target_compile_options(RendererTest PRIVATE
		$<TARGET_PROPERTY:Game,COMPILE_OPTIONS> -UNDEBUG)
	target_link_options(RendererTest PRIVATE $<TARGET_PROPERTY:Game,LINK_OPTIONS>)
	foreach(function
		vkCreateCommandPool vkCreateFence vkCreateSemaphore vkCreateShaderModule
		vkCreatePipelineLayout vkCreateImageView vkCreateGraphicsPipelines
		vkAcquireNextImageKHR vkQueuePresentKHR vkBeginCommandBuffer
		vkQueueSubmit2 vkGetPhysicalDeviceSurfaceFormatsKHR
		vkAllocateCommandBuffers vkEndCommandBuffer vkWaitForFences)
		target_link_options(RendererTest PRIVATE "-Wl,--wrap=${function}")
	endforeach()
	add_test(NAME Renderer COMMAND RendererTest)
	set_tests_properties(Renderer PROPERTIES
		TIMEOUT 60
		FAIL_REGULAR_EXPRESSION "Vulkan error:;VUID-;SYNC-;runtime error:;ERROR: AddressSanitizer;ERROR: LeakSanitizer")
endif()
