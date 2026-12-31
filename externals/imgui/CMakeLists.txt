project(imgui)

add_library(imgui
	imgui.cpp
	imgui_demo.cpp
	imgui_draw.cpp
	imgui_tables.cpp
	imgui_widgets.cpp
	backends/imgui_impl_sdl3.cpp
	backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui PUBLIC . backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)
# (17, not the 14 it came with: our right-to-left changes use it, and MSVC
# refuses what GCC and Clang only warn of)
set_property(TARGET imgui PROPERTY CXX_STANDARD 17)
add_library(imgui::imgui ALIAS imgui)
