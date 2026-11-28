#include "printsdf/scene.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

#include "printsdf/ops.h"
#include "printsdf/primitives.h"

namespace printsdf {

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
  const float r = std::max(p.sphere_radius, p.box_half) + p.blend_k + 0.05f;
  const float h = std::max(p.sphere_radius, p.box_height) + p.blend_k + 0.05f;
  return {Vec3(-r, -h, -r), Vec3(r, h, r)};
}

std::string scene_to_json(const SceneParams& p) {
  std::ostringstream os;
  os << "{\n  \"version\": 1,\n  \"name\": \"interactive scene\",\n"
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
