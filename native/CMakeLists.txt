cmake_minimum_required(VERSION 3.20)
project(BlendRay LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

# ---- GLFW 3.4 ----
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG        3.4
  GIT_SHALLOW    TRUE
)

# ---- Dear ImGui v1.91.8 ----
FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG        v1.91.8
  GIT_SHALLOW    TRUE
)

# ---- stb (header-only PNG write) ----
FetchContent_Declare(
  stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG        master
  GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(glfw imgui stb)

# Build Dear ImGui static library (with GLFW + OpenGL3 backends)
add_library(imgui_lib STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_lib PUBLIC
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC glfw)

# ---- BlendRay Executable ----
add_executable(BlendRay
  src/main.cpp
  src/renderer.cpp
  src/textures.cpp
  src/exporter.cpp
  src/mesh_asset.cpp
  src/ai_worker_runner.cpp
  src/sdf_ai_runner.cpp
  src/sdf_composer.cpp
  src/schematics.cpp
  src/project.cpp
  src/bench.cpp
  src/oidn_denoiser.cpp
  src/ui.cpp
)

target_include_directories(BlendRay PRIVATE
  src
  ${stb_SOURCE_DIR}
)

target_link_libraries(BlendRay PRIVATE
  imgui_lib
  glfw
  opengl32
  comdlg32
  gdi32
  user32
  shell32
  dwmapi
)

if (MINGW)
  target_link_options(BlendRay PRIVATE -static-libgcc -static-libstdc++ -static -lpthread)
endif()

# Copy shaders & assets next to the executable on build
add_custom_command(TARGET BlendRay POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/shaders
    $<TARGET_FILE_DIR:BlendRay>/shaders
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/assets
    $<TARGET_FILE_DIR:BlendRay>/assets
)
