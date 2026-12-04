cmake_minimum_required(VERSION 3.20)
project(PrintSDF VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PRINTSDF_BUILD_TESTS  "Build unit tests" ON)
option(PRINTSDF_BUILD_VIEWER "Build the interactive viewer (Win32, no external deps)" ON)

if(MSVC)
  add_compile_options(/W4 /permissive-)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------- core
add_library(printsdf_core STATIC
  src/core/sdf.cpp
  src/core/primitives.cpp
  src/core/ops.cpp
  src/core/json.cpp
  src/core/json_parse.cpp
  src/core/stroke_builder.cpp
  src/core/scene.cpp
  src/core/analysis.cpp
  src/core/report.cpp
  src/core/feature_histogram.cpp
  src/core/opening.cpp
  src/render/cpu_renderer.cpp
  src/render/surface_nets.cpp
  src/render/heatmap.cpp
)
target_include_directories(printsdf_core PUBLIC include src)
target_link_libraries(printsdf_core PUBLIC Threads::Threads)

# ---------------------------------------------------------------- cli
add_executable(printsdf_cli src/cli/main.cpp)
target_link_libraries(printsdf_cli PRIVATE printsdf_core)

# ---------------------------------------------------------------- viewer
if(PRINTSDF_BUILD_VIEWER)
  if(WIN32)
    add_executable(printsdf_viewer src/viewer/main.cpp)
    target_link_libraries(printsdf_viewer PRIVATE printsdf_core user32 gdi32)
  else()
    add_executable(printsdf_viewer src/viewer/main.cpp)
    target_link_libraries(printsdf_viewer PRIVATE printsdf_core)
    message(STATUS "Viewer is a Win32 build; non-Windows builds get the CLI only.")
  endif()
endif()

# ---------------------------------------------------------------- tests
if(PRINTSDF_BUILD_TESTS)
  enable_testing()
  add_executable(printsdf_tests tests/test_core.cpp)
  target_link_libraries(printsdf_tests PRIVATE printsdf_core)
  add_test(NAME core COMMAND printsdf_tests)
endif()
