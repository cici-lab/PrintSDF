#include "printsdf/scene.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

#include "printsdf/ops.h"
#include "printsdf/primitives.h"

namespace printsdf {

const char* preset_name(Preset preset) {
  switch (preset) {
    case Preset::kSphere: return "sphere";
    case Preset::kBox: return "box";
    case Preset::kDumbbell: return "dumbbell";
    case Preset::kCup: return "cup";
    case Preset::kThinShell: return "thin shell (cut)";
    case Preset::kBridge: return "bridge";
    default: return "?";
  }
}

NodePtr build_preset(Preset preset) {
  switch (preset) {
    case Preset::kSphere:
      return std::make_shared<Sphere>(0.60f);
    case Preset::kBox:
      return std::make_shared<Box>(Vec3(0.50f, 0.35f, 0.40f));
    case Preset::kDumbbell: {
      auto left = std::make_shared<Translate>(std::make_shared<Sphere>(0.26f), Vec3(-0.46f, 0, 0));
      auto bar = std::make_shared<Box>(Vec3(0.34f, 0.075f, 0.075f));
      auto right = std::make_shared<Translate>(std::make_shared<Sphere>(0.26f), Vec3(0.46f, 0, 0));
      return std::make_shared<Union>(std::vector<NodePtr>{left, bar, right});
    }
    case Preset::kCup: {
      // A smooth subtraction rounds the rim; a hard subtraction leaves a razor edge that
      // surface nets turns into non-manifold edges (caught by the six-preset check).
      auto outer = std::make_shared<Sphere>(0.55f);
      auto inner = std::make_shared<Translate>(std::make_shared<Sphere>(0.42f), Vec3(0, 0.18f, 0));
      return std::make_shared<SmoothSubtraction>(outer, inner, 0.10f);
    }
    case Preset::kThinShell: {
      // A 0.05 shell, cut in half so the wall is visible in the viewport (and so the
      // thickness feedback has something obvious to point at).
      auto outer = std::make_shared<Sphere>(0.60f);
      auto inner = std::make_shared<Sphere>(0.55f);
      auto shell = std::make_shared<Subtraction>(outer, inner);
      auto cutter = std::make_shared<Plane>(Vec3(0.0f, -1.0f, 0.0f), 0.0f);  // removes y > 0
      return std::make_shared<Subtraction>(shell, cutter);
    }
    case Preset::kBridge: {
      auto pillar_l = std::make_shared<Translate>(std::make_shared<Box>(Vec3(0.09f, 0.20f, 0.09f)), Vec3(-0.42f, 0.20f, 0));
      auto pillar_r = std::make_shared<Translate>(std::make_shared<Box>(Vec3(0.09f, 0.20f, 0.09f)), Vec3(0.42f, 0.20f, 0));
      auto deck = std::make_shared<Translate>(std::make_shared<Box>(Vec3(0.55f, 0.06f, 0.30f)), Vec3(0, 0.44f, 0));
      return std::make_shared<Union>(std::vector<NodePtr>{pillar_l, pillar_r, deck});
    }
    default:
      return std::make_shared<Sphere>(0.6f);
  }
}

Aabb preset_bounds(Preset preset) {
  switch (preset) {
    case Preset::kSphere: return {Vec3(-0.62f, -0.62f, -0.62f), Vec3(0.62f, 0.62f, 0.62f)};
    case Preset::kBox: return {Vec3(-0.52f, -0.37f, -0.42f), Vec3(0.52f, 0.37f, 0.42f)};
    case Preset::kDumbbell: return {Vec3(-0.74f, -0.28f, -0.28f), Vec3(0.74f, 0.28f, 0.28f)};
    case Preset::kCup: return {Vec3(-0.57f, -0.57f, -0.57f), Vec3(0.57f, 0.57f, 0.57f)};
    case Preset::kThinShell: return {Vec3(-0.62f, -0.62f, -0.62f), Vec3(0.62f, 0.62f, 0.62f)};
    case Preset::kBridge: return {Vec3(-0.57f, -0.03f, -0.32f), Vec3(0.57f, 0.52f, 0.32f)};
    default: return {Vec3(-1, -1, -1), Vec3(1, 1, 1)};
  }
}

namespace {
std::string find_number(const std::string& text, const std::string& key) {
  const std::size_t k = text.find("\"" + key + "\"");
  if (k == std::string::npos) return {};
  const std::size_t colon = text.find(':', k);
  if (colon == std::string::npos) return {};
  std::size_t begin = colon + 1;
  while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t')) ++begin;
  std::size_t end = begin;
  while (end < text.size() && (std::isdigit(static_cast<unsigned char>(text[end])) ||
                               text[end] == '-' || text[end] == '+' || text[end] == '.'))
    ++end;
  return text.substr(begin, end - begin);
}
}  // namespace

NodePtr build_scene(const SceneParams& p) {
  if (p.preset >= 1 && p.preset <= static_cast<int>(Preset::kCount)) {
    return build_preset(static_cast<Preset>(p.preset - 1));
  }
  auto sphere = std::make_shared<Sphere>(p.sphere_radius);
  auto box = std::make_shared<Box>(Vec3(p.box_half, p.box_height, p.box_half));
  switch (p.mode) {
    case 0: return std::make_shared<Union>(std::vector<NodePtr>{sphere, box});
    case 2: return std::make_shared<Subtraction>(box, sphere);
    case 3: return sphere;
    default:
      return std::make_shared<SmoothUnion>(sphere, box, p.blend_k > 0.001f ? p.blend_k : 0.001f);
  }
}

Aabb scene_bounds(const SceneParams& p) {
  if (p.preset >= 1 && p.preset <= static_cast<int>(Preset::kCount)) {
    return preset_bounds(static_cast<Preset>(p.preset - 1));
  }
  const float r = std::max(p.sphere_radius, p.box_half) + p.blend_k + 0.05f;
  const float h = std::max(p.sphere_radius, p.box_height) + p.blend_k + 0.05f;
  return {Vec3(-r, -h, -r), Vec3(r, h, r)};
}

std::string scene_to_json(const SceneParams& p) {
  std::ostringstream os;
  os << "{\n  \"version\": 1,\n  \"name\": \"interactive scene\",\n"
     << "  \"preset\": " << p.preset << ",\n"
     << "  \"preset_name\": \"" << (p.preset >= 1 ? preset_name(static_cast<Preset>(p.preset - 1)) : "custom") << "\",\n"
     << "  \"mode\": " << p.mode << ",\n"
     << "  \"sphere_radius\": " << p.sphere_radius << ",\n"
     << "  \"box_half\": " << p.box_half << ",\n"
     << "  \"box_height\": " << p.box_height << ",\n"
     << "  \"blend_k\": " << p.blend_k << ",\n"
     << "  \"twist\": " << p.twist << "\n}\n";
  return os.str();
}

bool scene_from_json(const std::string& text, SceneParams* p) {
  if (!p) return false;
  const std::string mode = find_number(text, "mode");
  if (mode.empty()) return false;  // not our format
  p->mode = std::atoi(mode.c_str());
  auto read = [&](const char* key, float fallback) {
    const std::string v = find_number(text, key);
    return v.empty() ? fallback : static_cast<float>(std::atof(v.c_str()));
  };
  const std::string preset = find_number(text, "preset");
  p->preset = preset.empty() ? 0 : std::atoi(preset.c_str());
  p->sphere_radius = read("sphere_radius", p->sphere_radius);
  p->box_half = read("box_half", p->box_half);
  p->box_height = read("box_height", p->box_height);
  p->blend_k = read("blend_k", p->blend_k);
  p->twist = read("twist", p->twist);
  return true;
}

bool save_scene(const std::string& path, const SceneParams& params) {
  std::ofstream out(path);
  if (!out) return false;
  out << scene_to_json(params);
  return static_cast<bool>(out);
}

bool load_scene(const std::string& path, SceneParams* params) {
  std::ifstream in(path);
  if (!in) return false;
  std::ostringstream ss;
  ss << in.rdbuf();
  return scene_from_json(ss.str(), params);
}

}  // namespace printsdf
