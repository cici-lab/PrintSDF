#include "printsdf/scene.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "printsdf/json_value.h"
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
      auto outer = std::make_shared<Sphere>(0.55f);
      auto inner = std::make_shared<Translate>(std::make_shared<Sphere>(0.42f), Vec3(0, 0.18f, 0));
      return std::make_shared<SmoothSubtraction>(outer, inner, 0.10f);
    }
    case Preset::kThinShell: {
      auto outer = std::make_shared<Sphere>(0.60f);
      auto inner = std::make_shared<Sphere>(0.55f);
      auto shell = std::make_shared<Subtraction>(outer, inner);
      auto cutter = std::make_shared<Plane>(Vec3(0.0f, -1.0f, 0.0f), 0.0f);
      return std::make_shared<Subtraction>(shell, cutter);
    }
    case Preset::kBridge: {
      auto pl = std::make_shared<Translate>(std::make_shared<Box>(Vec3(0.09f, 0.20f, 0.09f)), Vec3(-0.42f, 0.20f, 0));
      auto pr = std::make_shared<Translate>(std::make_shared<Box>(Vec3(0.09f, 0.20f, 0.09f)), Vec3(0.42f, 0.20f, 0));
      auto deck = std::make_shared<Translate>(std::make_shared<Box>(Vec3(0.55f, 0.06f, 0.30f)), Vec3(0, 0.44f, 0));
      return std::make_shared<Union>(std::vector<NodePtr>{pl, pr, deck});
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

std::size_t SceneParams::add_count() const {
  return static_cast<std::size_t>(std::count_if(strokes.begin(), strokes.end(),
                                                [](const Stroke& s) { return s.kind == 0; }));
}

std::size_t SceneParams::carve_count() const {
  return static_cast<std::size_t>(std::count_if(strokes.begin(), strokes.end(),
                                                [](const Stroke& s) { return s.kind != 0; }));
}

std::size_t SceneParams::segment_count() const {
  std::size_t n = 0;
  for (const Stroke& s : strokes) n += s.path.size() > 1 ? s.path.size() - 1 : 1;
  return n;
}

namespace {

Vec3 read_vec3(const JValue* v, const Vec3& fallback) {
  if (!v || v->type != JValue::Type::kArray || v->array.size() != 3) return fallback;
  return Vec3(static_cast<float>(v->array[0].number_or(0.0)),
              static_cast<float>(v->array[1].number_or(0.0)),
              static_cast<float>(v->array[2].number_or(0.0)));
}

}  // namespace

NodePtr build_base(const SceneParams& p) {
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

// A stroke becomes a chain of capsules, merged into one node (balanced tree keeps eval depth low).
NodePtr build_stroke_node(const Stroke& s) {
  if (s.path.empty()) return nullptr;
  if (s.path.size() == 1) {
    return std::make_shared<Translate>(std::make_shared<Sphere>(s.radius), s.path[0]);
  }
  std::vector<NodePtr> segments;
  segments.reserve(s.path.size() - 1);
  for (std::size_t i = 0; i + 1 < s.path.size(); ++i) {
    segments.push_back(std::make_shared<Capsule>(s.path[i], s.path[i + 1], s.radius));
  }
  while (segments.size() > 1) {
    std::vector<NodePtr> merged;
    merged.reserve((segments.size() + 1) / 2);
    for (std::size_t i = 0; i < segments.size(); i += 2) {
      if (i + 1 < segments.size()) {
        merged.push_back(std::make_shared<Union>(std::vector<NodePtr>{segments[i], segments[i + 1]}));
      } else {
        merged.push_back(segments[i]);
      }
    }
    segments.swap(merged);
  }
  return segments.front();
}

NodePtr build_scene(const SceneParams& p) {
  NodePtr node = build_base(p);
  for (const Stroke& s : p.strokes) {
    NodePtr stroke = build_stroke_node(s);
    if (!stroke) continue;
    const float k = s.blend > 0.0005f ? s.blend : 0.0005f;
    if (s.kind == 0) {
      node = std::make_shared<SmoothUnion>(node, stroke, k);
    } else {
      node = std::make_shared<SmoothSubtraction>(node, stroke, k);
    }
  }
  return node;
}

Aabb scene_bounds(const SceneParams& p) {
  Aabb box = (p.preset >= 1 && p.preset <= static_cast<int>(Preset::kCount))
                 ? preset_bounds(static_cast<Preset>(p.preset - 1))
                 : Aabb(Vec3(-(std::max(p.sphere_radius, p.box_half) + p.blend_k + 0.05f),
                             -(std::max(p.sphere_radius, p.box_height) + p.blend_k + 0.05f),
                             -(std::max(p.sphere_radius, p.box_half) + p.blend_k + 0.05f)),
                         Vec3(std::max(p.sphere_radius, p.box_half) + p.blend_k + 0.05f,
                              std::max(p.sphere_radius, p.box_height) + p.blend_k + 0.05f,
                              std::max(p.sphere_radius, p.box_half) + p.blend_k + 0.05f));
  for (const Stroke& s : p.strokes) {
    const float r = s.radius + s.blend;
    for (const Vec3& q : s.path) {
      box.expand(Aabb(Vec3(q.x - r, q.y - r, q.z - r), Vec3(q.x + r, q.y + r, q.z + r)));
    }
  }
  return box.expanded(0.02f);
}

std::string scene_to_json(const SceneParams& p) {
  std::ostringstream os;
  os << "{\n  \"version\": 3,\n  \"name\": \"interactive scene\",\n"
     << "  \"preset\": " << p.preset << ",\n"
     << "  \"preset_name\": \""
     << (p.preset >= 1 ? preset_name(static_cast<Preset>(p.preset - 1)) : "custom") << "\",\n"
     << "  \"mode\": " << p.mode << ",\n"
     << "  \"sphere_radius\": " << p.sphere_radius << ",\n"
     << "  \"box_half\": " << p.box_half << ",\n"
     << "  \"box_height\": " << p.box_height << ",\n"
     << "  \"blend_k\": " << p.blend_k << ",\n"
     << "  \"strokes\": [\n";
  for (std::size_t i = 0; i < p.strokes.size(); ++i) {
    const Stroke& s = p.strokes[i];
    os << "    {\"kind\": " << s.kind << ", \"radius\": " << s.radius
       << ", \"blend\": " << s.blend << ", \"path\": [";
    for (std::size_t j = 0; j < s.path.size(); ++j) {
      const Vec3& q = s.path[j];
      os << "[" << q.x << ", " << q.y << ", " << q.z << "]" << (j + 1 < s.path.size() ? ", " : "");
    }
    os << "]}" << (i + 1 < p.strokes.size() ? "," : "") << "\n";
  }
  os << "  ]\n}\n";
  return os.str();
}

bool scene_from_json(const std::string& text, SceneParams* p) {
  if (!p) return false;
  bool ok = false;
  const JValue root = parse_json(text, &ok);
  if (!ok || root.type != JValue::Type::kObject) return false;
  if (!root.find("mode") && !root.find("preset")) return false;

  p->preset = static_cast<int>(root.find("preset") ? root.find("preset")->number_or(0) : 0);
  p->mode = static_cast<int>(root.find("mode") ? root.find("mode")->number_or(1) : 1);
  auto num = [&](const char* key, float fallback) {
    const JValue* v = root.find(key);
    return v ? static_cast<float>(v->number_or(fallback)) : fallback;
  };
  p->sphere_radius = num("sphere_radius", p->sphere_radius);
  p->box_half = num("box_half", p->box_half);
  p->box_height = num("box_height", p->box_height);
  p->blend_k = num("blend_k", p->blend_k);

  p->strokes.clear();
  const JValue* strokes = root.find("strokes");
  if (strokes && strokes->type == JValue::Type::kArray) {
    for (const JValue& item : strokes->array) {
      if (item.type != JValue::Type::kObject) continue;
      Stroke s;
      s.kind = static_cast<int>(item.find("kind") ? item.find("kind")->number_or(0) : 0);
      s.radius = static_cast<float>(item.find("radius") ? item.find("radius")->number_or(0.12) : 0.12);
      s.blend = static_cast<float>(item.find("blend") ? item.find("blend")->number_or(0.05) : 0.05);
      const JValue* path = item.find("path");
      if (path && path->type == JValue::Type::kArray) {
        for (const JValue& pt : path->array) s.path.push_back(read_vec3(&pt, Vec3(0, 0, 0)));
      } else {
        // older files stored a single centre point -- accept them
        s.path.push_back(read_vec3(item.find("center"), Vec3(0, 0, 0)));
      }
      p->strokes.push_back(s);
    }
  }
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
