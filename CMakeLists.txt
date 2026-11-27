cmake_minimum_required(VERSION 3.20)
project(PrintSDF VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PRINTSDF_BUILD_TESTS  "Build unit tests"                 ON)
option(PRINTSDF_BUILD_VIEWER "Build interactive GLFW/ImGui viewer (fetches deps)" OFF)

if(MSVC)
  add_compile_options(/W4 /permissive-)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------- core
add_library(printsdf_core STATIC
  src/core/sdf.cpp
  src/core/primitives.cpp
  src/core/ops.cpp
  src/core/json.cpp
  src/render/cpu_renderer.cpp
)
target_include_directories(printsdf_core PUBLIC include src)

# ---------------------------------------------------------------- cli
add_executable(printsdf_cli src/cli/main.cpp)
target_link_libraries(printsdf_cli PRIVATE printsdf_core)

# ---------------------------------------------------------------- tests
if(PRINTSDF_BUILD_TESTS)
  enable_testing()
  add_executable(printsdf_tests tests/test_core.cpp)
  target_link_libraries(printsdf_tests PRIVATE printsdf_core)
  add_test(NAME core COMMAND printsdf_tests)
endif()

# ---------------------------------------------------------------- viewer (W1)
if(PRINTSDF_BUILD_VIEWER)
  include(FetchContent)
  FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
    GIT_SHALLOW    TRUE)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(glfw)

  add_executable(printsdf_viewer src/viewer/main.cpp)
  target_link_libraries(printsdf_viewer PRIVATE printsdf_core glfw)
endif()
