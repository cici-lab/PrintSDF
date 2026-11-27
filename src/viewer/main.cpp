// W1 deliverable: GLFW window + Dear ImGui panel + GLSL sphere tracer.
// Enable with -DPRINTSDF_BUILD_VIEWER=ON (fetches GLFW on first configure).
//
// Plan for W1:
//   1. compile the scene tree to GLSL (src/render/glsl_codegen.cpp)
//   2. full-screen triangle, fragment shader = sphere tracing
//   3. imgui panel: node tree, parameter sliders, camera, HUD
//   4. pixel-by-pixel comparison against render_cpu() for the CPU/GPU consistency figure
#include <cstdio>

int main() {
  std::printf("PrintSDF viewer placeholder -- implemented in W1.\n");
  std::printf("Meanwhile use: printsdf_cli demo\n");
  return 0;
}
