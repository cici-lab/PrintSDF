#pragma once

#include <string>

#include "printsdf/sdf.h"

namespace printsdf {

struct Camera {
  Vec3 eye{2.1f, 1.35f, 2.1f};
  Vec3 target{0.0f, 0.0f, 0.0f};
  Vec3 up{0.0f, 1.0f, 0.0f};
  float fov_degrees = 45.0f;
};

struct RenderSettings {
  int width = 640;
  int height = 480;
  int max_steps = 160;
  float epsilon = 1e-3f;
  float max_distance = 20.0f;
};

struct RenderStats {
  long long rays = 0;
  long long field_evaluations = 0;
  long long misses = 0;
};

// Sphere-traces the field into an 8-bit RGB buffer (row-major, top row first).
// This is the CPU reference backend: the GPU shader must match it pixel by pixel.
void render_cpu(const SdfNode& node, const Camera& camera, const RenderSettings& settings,
                unsigned char* rgb, RenderStats* stats);

// Writes a binary PPM (P6). Returns false if the file cannot be opened.
bool write_ppm(const std::string& path, int width, int height, const unsigned char* rgb);

}  // namespace printsdf
