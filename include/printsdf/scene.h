#pragma once

#include <string>
#include <vector>

#include "printsdf/sdf.h"

namespace printsdf {

// Six showcase models the viewer can switch between with keys 1..6.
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

// A sculpting stroke: a ball of material that is either blobbed on (add) or carved out.
struct Stroke {
  int kind = 0;                  // 0 = add (smooth union), 1 = carve (smooth subtraction)
  Vec3 center{0, 0, 0};
  float radius = 0.12f;
  float blend = 0.05f;           // how soft the stroke merges with what is already there
};

// The editable state of the scene: base model + sculpting strokes.
struct SceneParams {
  int preset = 0;                // 0 = parametric base, 1..6 = Preset + 1
  int mode = 1;                  // 0 union, 1 smooth union, 2 subtraction, 3 sphere only
  float sphere_radius = 0.52f;
  float box_half = 0.70f;
  float box_height = 0.16f;
  float blend_k = 0.20f;
  float twist = 0.0f;            // reserved
  std::vector<Stroke> strokes;   // applied in order on top of the base

  std::size_t add_count() const;
  std::size_t carve_count() const;
};

NodePtr build_base(const SceneParams& params);
NodePtr build_scene(const SceneParams& params);   // base + strokes
Aabb scene_bounds(const SceneParams& params);

std::string scene_to_json(const SceneParams& params);
bool scene_from_json(const std::string& text, SceneParams* params);

bool save_scene(const std::string& path, const SceneParams& params);
bool load_scene(const std::string& path, SceneParams* params);

}  // namespace printsdf
