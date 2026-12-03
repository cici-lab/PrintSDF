#pragma once

#include <string>
#include <vector>
#include <cstddef>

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

// Brush cross-section. A ball is just the circular case: everything is swept along the stroke path.
enum class BrushShape {
  kBall = 0,   // capsule chain (round)
  kBox,        // oriented cubes -> square rod
  kPlate,      // flat oriented slab -> chisel / ribbon
  kRod,        // thin square rod -> fine grooves / details
  kCone,       // tapered round cone chain -> horn / spike
  kCount
};

const char* brush_shape_name(BrushShape shape);

// How the brush combines with the model.
enum class BrushStyle {
  kBoolean = 0,  // smooth union / smooth subtraction (what P1 did)
  kClay,         // inflate/deflate along the normal: f' = f - amount * weight
  kCount
};

const char* brush_style_name(BrushStyle style);

struct Stroke {
  int kind = 0;                 // 0 add, 1 carve
  int shape = 0;                // BrushShape
  int style = 0;                // BrushStyle
  float radius = 0.12f;
  float blend = 0.05f;
  std::vector<Vec3> path;       // >= 1 point; consecutive points become segments
  std::vector<Vec3> normals;    // optional per-point surface normals (orient non-round shapes)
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
  std::size_t clay_count() const;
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
