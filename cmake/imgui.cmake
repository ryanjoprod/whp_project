# One name for Dear ImGui plus the SDL3 and SDL renderer backends the app uses.
add_library(whp_imgui INTERFACE)

if (WIN32)
	find_package(imgui CONFIG REQUIRED)  #vcpkg
	target_link_libraries(whp_imgui INTERFACE imgui::imgui)
else()
	# Keep this tag equal to the imgui version vcpkg gives you on Windows
	find_package(SDL3 CONFIG REQUIRED)

	include(FetchContent)
	FetchContent_Declare(imgui_src
		GIT_REPOSITORY https://github.com/ocornut/imgui.git
		GIT_TAG v1.92.8
		GIT_SHALLOW TRUE
	)
	FetchContent_MakeAvailable(imgui_src)

	add_library(imgui_backends STATIC
		${imgui_src_SOURCE_DIR}/imgui.cpp
		${imgui_src_SOURCE_DIR}/imgui_draw.cpp
		${imgui_src_SOURCE_DIR}/imgui_tables.cpp
		${imgui_src_SOURCE_DIR}/imgui_widgets.cpp
		${imgui_src_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
		${imgui_src_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
		${imgui_src_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
	)
	target_include_directories(imgui_backends SYSTEM PUBLIC
		${imgui_src_SOURCE_DIR}
		${imgui_src_SOURCE_DIR}/backends
		${imgui_src_SOURCE_DIR}/misc/cpp
	)
	target_link_libraries(imgui_backends PUBLIC SDL3::SDL3-shared)
	target_link_libraries(whp_imgui INTERFACE imgui_backends)
endif()
