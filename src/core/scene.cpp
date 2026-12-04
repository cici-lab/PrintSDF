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

const char* brush_shape_name(BrushShape shape) {
  switch (shape) {
    case BrushShape::kBall: return "ball";
    case BrushShape::kBox: return "box";
    case BrushShape::kPlate: return "plate";
    case BrushShape::kRod: return "rod";
    case BrushShape::kCone: return "cone";
    default: return "?";
  }
}

const char* brush_style_name(BrushStyle style) {
  switch (style) {
    case BrushStyle::kBoolean: return "boolean";
    case BrushStyle::kClay: return "clay";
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

std::size_t SceneParams::clay_count() const {
  return static_cast<std::size_t>(std::count_if(strokes.begin(), strokes.end(),
                                                [](const Stroke& s) { return s.style == 1; }));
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

// Orthonormal frame at path point i: y = surface normal, x = path tangent.
struct Basis {
  Vec3 x, y, z;
};

Basis basis_at(const Stroke& s, std::size_t i) {
  Basis b;
  if (s.normals.size() == s.path.size() && length(s.normals[i]) > 1e-5f) {
    b.y = normalize(s.normals[i]);
  } else {
    b.y = length(s.path[i]) > 1e-5f ? normalize(s.path[i]) : Vec3(0, 1, 0);
  }
  Vec3 tangent;
  if (i + 1 < s.path.size()) tangent = s.path[i + 1] - s.path[i];
  else if (i > 0) tangent = s.path[i] - s.path[i - 1];
  tangent = tangent - b.y * dot(tangent, b.y);
  if (length(tangent) < 1e-5f) {
    tangent = cross(b.y, Vec3(1, 0, 0));
    if (length(tangent) < 1e-5f) tangent = cross(b.y, Vec3(0, 0, 1));
  }
  b.x = normalize(tangent);
  b.z = cross(b.x, b.y);
  return b;
}

NodePtr balanced_union(const std::vector<NodePtr>& input) {
  if (input.empty()) return nullptr;
  if (input.size() == 1) return input.front();
  std::vector<NodePtr> level = input;
  while (level.size() > 1) {
    std::vector<NodePtr> next;
    next.reserve((level.size() + 1) / 2);
    for (std::size_t i = 0; i < level.size(); i += 2) {
      if (i + 1 < level.size()) {
        next.push_back(std::make_shared<Union>(std::vector<NodePtr>{level[i], level[i + 1]}));
      } else {
        next.push_back(level[i]);
      }
    }
    level.swap(next);
  }
  return level.front();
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

// A stroke becomes a swept shape: round = capsule chain, box/plate/disc = oriented stamps,
// cone = tapered round-cone chain (horns / spikes).
NodePtr build_stroke_node(const Stroke& s) {
  if (s.path.empty()) return nullptr;
  if (s.path.size() == 1) {
    return std::make_shared<Translate>(std::make_shared<Sphere>(s.radius), s.path[0]);
  }

  const BrushShape shape = static_cast<BrushShape>(s.shape);

  if (shape == BrushShape::kBall) {
    std::vector<NodePtr> segments;
    segments.reserve(s.path.size() - 1);
    for (std::size_t i = 0; i + 1 < s.path.size(); ++i) {
      segments.push_back(std::make_shared<Capsule>(s.path[i], s.path[i + 1], s.radius));
    }
    return balanced_union(segments);
  }

  if (shape == BrushShape::kCone) {
    std::vector<NodePtr> segments;
    const float n = static_cast<float>(s.path.size() - 1);
    for (std::size_t i = 0; i + 1 < s.path.size(); ++i) {
      const float ta = 1.0f - 0.65f * (static_cast<float>(i) / n);
      const float tb = 1.0f - 0.65f * (static_cast<float>(i + 1) / n);
      segments.push_back(std::make_shared<RoundCone>(s.path[i], s.path[i + 1],
                                                     s.radius * ta, s.radius * tb));
    }
    return balanced_union(segments);
  }

  // box / plate / rod: one oriented box per path SEGMENT. Building one box per segment (instead
  // of one small stamp per point) keeps consecutive boxes overlapping end-to-end, which the
  // dual-grid mesher handles cleanly -- per-point stamps left tangential crossings that showed up
  // as non-manifold edges.
  float thickness = 0.60f;  // half extent along the surface normal
  float width = 0.60f;      // half extent across the stroke
  if (shape == BrushShape::kPlate) { thickness = 0.18f; width = 0.75f; }
  if (shape == BrushShape::kRod) { thickness = 0.18f; width = 0.18f; }

  // If the stroke is almost straight, sweep it with a single box: many short overlapping boxes leave
  // a visible ripple on the surface, and a straight drag is the common case.
  {
    const Vec3 first = s.path.front();
    const Vec3 last = s.path.back();
    const float span = length(last - first);
    if (span > 1e-4f) {
      const Vec3 dir = (last - first) * (1.0f / span);
      float max_dev = 0.0f;
      for (const Vec3& q : s.path) {
        const Vec3 d = q - first;
        max_dev = (std::max)(max_dev, length(d - dir * dot(d, dir)));
      }
      if (max_dev < 0.30f * s.radius) {
        Vec3 n(0, 1, 0);
        if (s.normals.size() == s.path.size()) {
          Vec3 acc(0, 0, 0);
          for (const Vec3& q : s.normals) acc = acc + q;
          if (length(acc) > 1e-5f) n = normalize(acc);
        } else if (length(first + last) > 1e-5f) {
          n = normalize(first + last);
        }
        Vec3 y = n - dir * dot(n, dir);
        if (length(y) < 1e-4f) {
          y = cross(dir, Vec3(0, 1, 0));
          if (length(y) < 1e-4f) y = cross(dir, Vec3(1, 0, 0));
        }
        y = normalize(y);
        const Vec3 z = cross(dir, y);
        const float round_r = (shape == BrushShape::kBox) ? 0.22f * s.radius : 0.0f;
        NodePtr local = std::make_shared<Box>(
            Vec3(0.5f * span + 0.45f * s.radius, thickness * s.radius, width * s.radius));
        if (round_r > 0.0f) local = std::make_shared<Round>(local, round_r);
        return std::make_shared<Frame>(local, (first + last) * 0.5f, dir, y, z);
      }
    }
  }

  std::vector<NodePtr> pieces;
  pieces.reserve(s.path.size() - 1);
  for (std::size_t i = 0; i + 1 < s.path.size(); ++i) {
    const Vec3 a = s.path[i];
    const Vec3 b = s.path[i + 1];
    const Vec3 delta = b - a;
    const float seg_len = length(delta);
    if (seg_len < 1e-6f) continue;
    const Vec3 x = delta * (1.0f / seg_len);
    Vec3 n = Vec3(0, 1, 0);
    if (s.normals.size() == s.path.size()) n = normalize(s.normals[i] + s.normals[i + 1]);
    else if (length(a + b) > 1e-5f) n = normalize(a + b);
    Vec3 y = n - x * dot(n, x);
    if (length(y) < 1e-4f) {
      y = cross(x, Vec3(0, 1, 0));
      if (length(y) < 1e-4f) y = cross(x, Vec3(1, 0, 0));
    }
    y = normalize(y);
    const Vec3 z = cross(x, y);
    const float round_r = (shape == BrushShape::kBox) ? 0.22f * s.radius : 0.0f;
    NodePtr local = std::make_shared<Box>(
        Vec3(0.5f * seg_len + 0.45f * s.radius, thickness * s.radius, width * s.radius));
    if (round_r > 0.0f) local = std::make_shared<Round>(local, round_r);
    pieces.push_back(std::make_shared<Frame>(local, (a + b) * 0.5f, x, y, z));
  }
  if (pieces.empty()) return nullptr;
  const float weld = (shape == BrushShape::kBox) ? 0.40f * s.radius : 0.25f * s.radius;
  NodePtr chain = pieces.front();
  for (std::size_t i = 1; i < pieces.size(); ++i) {
    chain = std::make_shared<SmoothUnion>(chain, pieces[i], weld);
  }
  return chain;
}

NodePtr build_scene(const SceneParams& p) {
  // Base is material 0; boolean strokes are 1..N in scene order. Clay strokes act as a tool
  // and do not own surface, so they are not tagged.
  NodePtr node = std::make_shared<AttributeTag>(build_base(p), 0, 0);
  for (std::size_t i = 0; i < p.strokes.size(); ++i) {
    const Stroke& s = p.strokes[i];
    NodePtr stroke = build_stroke_node(s);
    if (!stroke) continue;
    if (s.style == static_cast<int>(BrushStyle::kClay)) {
      // Push the surface along its own normal: no boolean, no hard edge.
      const float amount = (s.kind == 0 ? 1.0f : -1.0f) * (0.60f * s.radius);
      const float falloff = (std::max)(1.2f * s.radius, 0.01f);
      node = std::make_shared<Inflate>(node, stroke, amount, falloff);
      continue;
    }
    const int id = static_cast<int>(i) + 1;
    stroke = std::make_shared<AttributeTag>(stroke, id, id);
    float k = s.blend > 0.0005f ? s.blend : 0.0005f;
    const BrushShape shape_k = static_cast<BrushShape>(s.shape);
    if (shape_k != BrushShape::kBall && shape_k != BrushShape::kCone) {
      k = (std::max)(k, 0.18f * s.radius);  // flat faces meeting a curved surface need a wider crease
    }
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
    const float clay_out = (s.style == static_cast<int>(BrushStyle::kClay)) ? 0.60f * s.radius : 0.0f;
    const float r = s.radius + s.blend + clay_out;
    for (const Vec3& q : s.path) {
      box.expand(Aabb(Vec3(q.x - r, q.y - r, q.z - r), Vec3(q.x + r, q.y + r, q.z + r)));
    }
  }
  return box.expanded(0.02f);
}

std::string scene_to_json(const SceneParams& p) {
  std::ostringstream os;
  os << "{\n  \"version\": 4,\n  \"name\": \"interactive scene\",\n"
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
    os << "    {\"kind\": " << s.kind << ", \"shape\": " << s.shape << ", \"style\": " << s.style
       << ", \"radius\": " << s.radius << ", \"blend\": " << s.blend << ", \"path\": [";
    for (std::size_t j = 0; j < s.path.size(); ++j) {
      const Vec3& q = s.path[j];
      os << "[" << q.x << ", " << q.y << ", " << q.z << "]" << (j + 1 < s.path.size() ? ", " : "");
    }
    os << "]";
    if (!s.normals.empty()) {
      os << ", \"normals\": [";
      for (std::size_t j = 0; j < s.normals.size(); ++j) {
        const Vec3& q = s.normals[j];
        os << "[" << q.x << ", " << q.y << ", " << q.z << "]"
           << (j + 1 < s.normals.size() ? ", " : "");
      }
      os << "]";
    }
    os << "}" << (i + 1 < p.strokes.size() ? "," : "") << "\n";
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
      s.shape = static_cast<int>(item.find("shape") ? item.find("shape")->number_or(0) : 0);
      s.style = static_cast<int>(item.find("style") ? item.find("style")->number_or(0) : 0);
      s.radius = static_cast<float>(item.find("radius") ? item.find("radius")->number_or(0.12) : 0.12);
      s.blend = static_cast<float>(item.find("blend") ? item.find("blend")->number_or(0.05) : 0.05);
      const JValue* path = item.find("path");
      if (path && path->type == JValue::Type::kArray) {
        for (const JValue& pt : path->array) s.path.push_back(read_vec3(&pt, Vec3(0, 0, 0)));
      } else {
        s.path.push_back(read_vec3(item.find("center"), Vec3(0, 0, 0)));
      }
      const JValue* normals = item.find("normals");
      if (normals && normals->type == JValue::Type::kArray) {
        for (const JValue& n : normals->array) s.normals.push_back(read_vec3(&n, Vec3(0, 1, 0)));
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
