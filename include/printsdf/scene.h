#pragma once

#include <string>
#include <vector>

#include "printsdf/sdf.h"

namespace printsdf {

enum class Preset {
  kSphere = 0,
  kBox,
  kDumbbell,
  kCup,
  kThinShell,
  kBridge,
  kCount
};

const char* preset_name(Preset preset);
NodePtr build_preset(Preset preset);
Aabb preset_bounds(Preset preset);

// One sculpting stroke: a path (polyline) swept with a ball of the given radius.
// A drag therefore becomes ONE stroke object, not a pile of separate stamps.
struct Stroke {
  int kind = 0;                    // 0 = add (smooth union), 1 = carve (smooth subtraction)
  float radius = 0.12f;
  float blend = 0.05f;
  std::vector<Vec3> path;          // >= 1 point; consecutive points become capsule segments
};

struct SceneParams {
  int preset = 0;
  int mode = 1;
  float sphere_radius = 0.52f;
  float box_half = 0.70f;
  float box_height = 0.16f;
  float blend_k = 0.20f;
  float twist = 0.0f;
  std::vector<Stroke> strokes;

  std::size_t add_count() const;
  std::size_t carve_count() const;
  std::size_t segment_count() const;
};

NodePtr build_base(const SceneParams& params);
NodePtr build_stroke_node(const Stroke& stroke);
NodePtr build_scene(const SceneParams& params);
Aabb scene_bounds(const SceneParams& params);

std::string scene_to_json(const SceneParams& params);
bool scene_from_json(const std::string& text, SceneParams* params);

bool save_scene(const std::string& path, const SceneParams& params);
bool load_scene(const std::string& path, SceneParams* params);

}  // namespace printsdf
