// Dependency-free unit tests. ctest runs this binary; exit code != 0 means failure.
#include <cmath>
#include <cstdio>
#include <vector>

#include "printsdf/json.h"
#include "printsdf/mesh.h"
#include "printsdf/ops.h"
#include "printsdf/primitives.h"
#include "printsdf/scene.h"

using namespace printsdf;

namespace {
int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
  ++checks;
  if (!condition) { ++failures; std::printf("FAIL: %s\n", what); }
}

void nearly(float a, float b, float tol, const char* what) {
  ++checks;
  if (std::fabs(a - b) > tol) {
    ++failures;
    std::printf("FAIL: %s (got %f, want %f +/- %f)\n", what, a, b, tol);
  }
}
}  // namespace

int main() {
  // ---- sphere
  const Sphere sphere(1.0f);
  nearly(sphere.eval(Vec3(0, 0, 0)), -1.0f, 1e-6f, "sphere centre = -r");
  nearly(sphere.eval(Vec3(1, 0, 0)), 0.0f, 1e-6f, "sphere on surface = 0");
  nearly(sphere.eval(Vec3(3, 0, 0)), 2.0f, 1e-6f, "sphere outside = r");
  nearly(sphere.lipschitz(), 1.0f, 1e-6f, "sphere K = 1");
  check(sphere.aabb().valid(), "sphere aabb valid");

  // ---- box
  const Box box(Vec3(0.5f, 0.5f, 0.5f));
  nearly(box.eval(Vec3(0, 0, 0)), -0.5f, 1e-6f, "box centre = -half");
  nearly(box.eval(Vec3(0.5f, 0, 0)), 0.0f, 1e-6f, "box on face = 0");
  nearly(box.eval(Vec3(0.8f, 0.8f, 0.8f)), std::sqrt(3.0f) * 0.3f, 1e-5f, "box corner");

  // ---- booleans
  const auto a = std::make_shared<Sphere>(1.0f);
  const auto b = std::make_shared<Sphere>(1.0f);
  const Union uni({a, b});
  const Intersection inter({a, b});
  nearly(uni.eval(Vec3(0, 0, 0)), -1.0f, 1e-6f, "union uses min");
  nearly(inter.eval(Vec3(0, 0, 0)), -1.0f, 1e-6f, "intersection uses max");
  {
    const auto ball = std::make_shared<Sphere>(1.0f);
    const auto cutter = std::make_shared<Plane>(Vec3(0.0f, 0.0f, -1.0f), 0.2f);
    const Subtraction half(ball, cutter);
    check(half.eval(Vec3(0.0f, 0.0f, -0.5f)) < 0.0f, "A - B keeps region outside B");
    check(half.eval(Vec3(0.0f, 0.0f, 0.8f)) > 0.0f, "A - B removes region inside B");
    const Subtraction flipped(cutter, ball);
    check(flipped.eval(Vec3(2.0f, 0.0f, 0.5f)) < 0.0f, "B - A keeps B outside A");
    check(half.eval(Vec3(2.0f, 0.0f, 0.5f)) > 0.0f, "A - B removes the same point");
  }

  // ---- smooth minimum
  nearly(smooth_min(0.4f, 0.1f, 0.01f) <= 0.1f + 1e-6f ? 1.0f : 0.0f, 1.0f, 0.0f, "smin <= min");
  nearly(smooth_min(0.4f, 0.1f, 0.0005f), 0.1f, 2e-3f, "smin(k->0) == min");
  {
    const SmoothUnion su(a, b, 0.2f);
    check(su.aabb().hi.x > a->aabb().hi.x, "smooth union aabb padded");
  }

  // ---- lipschitz bound honoured on samples
  {
    std::vector<NodePtr> kids{std::make_shared<Sphere>(0.7f), std::make_shared<Box>(Vec3(0.4f, 0.4f, 0.4f))};
    const Union u(kids);
    const float k = u.lipschitz();
    float worst = 0.0f;
    for (int i = 0; i < 200; ++i) {
      const float t = static_cast<float>(i) / 200.0f;
      const Vec3 p(-1.0f + 2.0f * t, 0.37f, -0.21f);
      const Vec3 q = p + Vec3(0.01f, -0.02f, 0.03f);
      worst = std::max(worst, std::fabs(u.eval(p) - u.eval(q)) / length(q - p));
    }
    check(worst <= k + 1e-3f, "field respects its Lipschitz bound");
  }

  // ---- gradients
  {
    const Vec3 p(0.8f, 0.3f, -0.2f);
    nearly(length(sphere.grad(p)), 1.0f, 1e-4f, "sphere |grad| = 1");
    const float h = 1e-3f;
    const Vec3 fd((sphere.eval(p + Vec3(h, 0, 0)) - sphere.eval(p - Vec3(h, 0, 0))) / (2 * h),
                  (sphere.eval(p + Vec3(0, h, 0)) - sphere.eval(p - Vec3(0, h, 0))) / (2 * h),
                  (sphere.eval(p + Vec3(0, 0, h)) - sphere.eval(p - Vec3(0, 0, h))) / (2 * h));
    nearly(length(sphere.grad(p) - fd), 0.0f, 1e-3f, "sphere gradient matches finite differences");
  }

  // ---- translation wrapper
  {
    const auto shifted = std::make_shared<Translate>(std::make_shared<Sphere>(0.5f), Vec3(1.0f, 0.0f, 0.0f));
    nearly(shifted->eval(Vec3(1.0f, 0.0f, 0.0f)), -0.5f, 1e-6f, "translated sphere centre");
    nearly(shifted->eval(Vec3(1.0f, 0.5f, 0.0f)), 0.0f, 1e-6f, "translated sphere surface");
    nearly(shifted->eval(Vec3(0.0f, 0.0f, 0.0f)), 0.5f, 1e-6f, "translated sphere old centre");
    nearly(shifted->lipschitz(), 1.0f, 1e-6f, "translation keeps K");
    check(shifted->aabb().lo.x > 0.4f, "translated aabb shifted");
  }

  // ---- six showcase presets: all buildable, watertight, single component
  {
    for (int i = 0; i < static_cast<int>(Preset::kCount); ++i) {
      SceneParams p;
      p.preset = i + 1;
      const auto s = build_scene(p);
      check(s != nullptr, "preset builds");
      const Mesh m = surface_nets(*s, scene_bounds(p), 96);
      const MeshStats ms = analyse(m);
      const bool hollow = (i == static_cast<int>(Preset::kThinShell));  // i is the 0-based preset index
      check(m.triangle_count() > 50, "preset has triangles");
      check(ms.closed, "preset mesh watertight");
      check(hollow ? (ms.components >= 1 && ms.components <= 2) : (ms.components == 1),
            "preset component count as expected");
      check(ms.volume > 0.0f, "preset outward orientation");
    }
  }

  // ---- sculpting strokes
  {
    SceneParams base;
    base.preset = 1;
    const float base_volume = analyse(surface_nets(*build_scene(base), scene_bounds(base), 64)).volume;

    SceneParams added = base;
    added.strokes.push_back({0, Vec3(0.6f, 0.0f, 0.0f), 0.25f, 0.06f});
    const MeshStats add_stats = analyse(surface_nets(*build_scene(added), scene_bounds(added), 64));
    check(add_stats.volume > base_volume + 0.01f, "add stroke increases volume");
    check(add_stats.closed, "add stroke watertight");
    check(added.add_count() == 1 && added.carve_count() == 0, "stroke counters");

    SceneParams carved = base;
    carved.strokes.push_back({1, Vec3(0.6f, 0.0f, 0.0f), 0.25f, 0.06f});
    const MeshStats carve_stats = analyse(surface_nets(*build_scene(carved), scene_bounds(carved), 64));
    check(carve_stats.volume < base_volume - 0.01f, "carve stroke removes volume");
    check(carve_stats.closed, "carve stroke watertight");
    check(carved.add_count() == 0 && carved.carve_count() == 1, "carve counter");

    // bounds must grow to contain strokes placed outside the base
    const Aabb b = scene_bounds(added);
    check(b.hi.x >= 0.85f - 1e-3f, "scene bounds grow to contain strokes");

    SceneParams doc = carved;
    doc.strokes.push_back({0, Vec3(-0.5f, 0.3f, 0.2f), 0.18f, 0.05f});
    SceneParams reloaded;
    check(scene_from_json(scene_to_json(doc), &reloaded), "scene with strokes parses");
    check(reloaded.strokes.size() == 2, "stroke count round trips");
    nearly(reloaded.strokes[0].center.x, doc.strokes[0].center.x, 1e-4f, "stroke centre round trips");
    check(reloaded.strokes[1].kind == 0, "stroke kind round trips");
    check(scene_from_json("{ \"strokes\": [] }", &reloaded) == false, "rejects file without mode/preset");
  }

  // ---- json
  {
    const auto scene = std::make_shared<SmoothUnion>(
        std::make_shared<Sphere>(0.5f), std::make_shared<Box>(Vec3(0.3f, 0.2f, 0.1f)), 0.1f);
    const std::string json = to_json(*scene);
    check(json.find("\"version\":1") != std::string::npos, "json has version");
    check(json.find("\"type\":\"smooth_union\"") != std::string::npos, "json has operator type");
  }

  // ---- scene round trip
  {
    SceneParams p;
    p.mode = 2;
    p.sphere_radius = 0.42f;
    p.box_half = 0.66f;
    p.blend_k = 0.17f;
    SceneParams q;
    check(scene_from_json(scene_to_json(p), &q), "scene json parses");
    check(q.mode == p.mode, "scene mode round trips");
    nearly(q.sphere_radius, p.sphere_radius, 1e-4f, "scene radius round trips");
    nearly(q.blend_k, p.blend_k, 1e-4f, "scene blend round trips");
    check(scene_from_json("{}", &q) == false, "rejects foreign json");
  }

  // ---- mesh export is watertight and outward oriented
  {
    SceneParams p;
    const auto scene = build_scene(p);
    const Mesh mesh = surface_nets(*scene, scene_bounds(p), 48);
    const MeshStats ms = analyse(mesh);
    check(mesh.triangle_count() > 100, "surface nets produces triangles");
    check(ms.closed, "surface nets mesh is watertight");
    check(ms.volume > 0.0f, "surface nets normals point outwards");
    check(ms.components == 1, "surface nets yields one component");
  }

  std::printf("%d checks, %d failures\n", checks, failures);
  if (failures == 0) std::printf("ALL TESTS PASSED\n");
  return failures == 0 ? 0 : 1;
}
