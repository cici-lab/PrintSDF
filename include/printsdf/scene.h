#pragma once

#include <string>

#include "printsdf/sdf.h"

namespace printsdf {

// The editable state of the demo scene: what the viewer's sliders/keys drive.
struct SceneParams {
  int mode = 1;            // 0 union, 1 smooth union, 2 subtraction, 3 sphere only
  float sphere_radius = 0.52f;
  float box_half = 0.70f;
  float box_height = 0.16f;
  float blend_k = 0.20f;
  float twist = 0.0f;      // reserved for W2 (domain operator)
};

NodePtr build_scene(const SceneParams& params);
Aabb scene_bounds(const SceneParams& params);

std::string scene_to_json(const SceneParams& params);
bool scene_from_json(const std::string& text, SceneParams* params);

bool save_scene(const std::string& path, const SceneParams& params);
bool load_scene(const std::string& path, SceneParams* params);

}  // namespace printsdf
