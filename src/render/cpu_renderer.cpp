#include "render/cpu_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace printsdf {

namespace {

// Closest hit along the ray. Steps by eval/K so warped fields cannot be overshot.
bool trace(const SdfNode& node, const Vec3& origin, const Vec3& dir, const RenderSettings& s,
           float* t_hit, long long* evals) {
  const float k = node.lipschitz();
  float t = 0.0f;
  for (int i = 0; i < s.max_steps; ++i) {
    const Vec3 p = origin + dir * t;
    const float d = node.eval(p);
    if (evals) ++(*evals);
    if (d < s.epsilon) { *t_hit = t; return true; }
    t += std::max(d / k, s.epsilon * 0.5f);
    if (t > s.max_distance) break;
  }
  return false;
}

Vec3 background(const Vec3& dir) {
  const float t = std::clamp(0.5f * (dir.y + 1.0f), 0.0f, 1.0f);
  return lerp(Vec3(0.10f, 0.12f, 0.16f), Vec3(0.55f, 0.62f, 0.72f), t);
}

}  // namespace

void render_cpu(const SdfNode& node, const Camera& camera, const RenderSettings& settings,
                unsigned char* rgb, RenderStats* stats) {
  const Vec3 forward = normalize(camera.target - camera.eye);
  const Vec3 right = normalize(cross(forward, camera.up));
  const Vec3 up = cross(right, forward);
  const float aspect = static_cast<float>(settings.width) / static_cast<float>(settings.height);
  const float half_height = std::tan(0.5f * camera.fov_degrees * 3.14159265358979f / 180.0f);

  if (stats) *stats = RenderStats{};
  const Vec3 light = normalize(Vec3(0.6f, 0.9f, 0.5f));

  for (int y = 0; y < settings.height; ++y) {
    for (int x = 0; x < settings.width; ++x) {
      const float u = (2.0f * (x + 0.5f) / settings.width - 1.0f) * aspect * half_height;
      const float v = (1.0f - 2.0f * (y + 0.5f) / settings.height) * half_height;
      const Vec3 dir = normalize(forward + right * u + up * v);

      float t = 0.0f;
      Vec3 color = background(dir);
      if (stats) ++stats->rays;
      if (trace(node, camera.eye, dir, settings, &t, stats ? &stats->field_evaluations : nullptr)) {
        const Vec3 p = camera.eye + dir * t;
        const Vec3 n = node.normal(p);
        const float diffuse = std::max(0.0f, dot(n, light));
        const float rim = std::pow(1.0f - std::max(0.0f, dot(n, -dir)), 3.0f);
        const Vec3 albedo(0.82f, 0.45f, 0.34f);
        color = albedo * (0.18f + 0.82f * diffuse) + Vec3(0.25f, 0.35f, 0.5f) * rim * 0.35f;
        // Cheap depth cue so the shape reads in a flat image.
        color = color * std::clamp(1.0f - 0.06f * t, 0.55f, 1.0f);
      } else if (stats) {
        ++stats->misses;
      }

      const int idx = 3 * (y * settings.width + x);
      rgb[idx + 0] = static_cast<unsigned char>(std::clamp(color.x, 0.0f, 1.0f) * 255.0f + 0.5f);
      rgb[idx + 1] = static_cast<unsigned char>(std::clamp(color.y, 0.0f, 1.0f) * 255.0f + 0.5f);
      rgb[idx + 2] = static_cast<unsigned char>(std::clamp(color.z, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
  }
}

bool write_ppm(const std::string& path, int width, int height, const unsigned char* rgb) {
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out << "P6\n" << width << " " << height << "\n255\n";
  out.write(reinterpret_cast<const char*>(rgb), static_cast<std::streamsize>(3 * width * height));
  return static_cast<bool>(out);
}

}  // namespace printsdf
