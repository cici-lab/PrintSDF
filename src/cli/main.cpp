// Command-line front end: render, evaluate, save/load, export, preset gallery, selftest.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "printsdf/json.h"
#include "printsdf/mesh.h"
#include "printsdf/ops.h"
#include "printsdf/primitives.h"
#include "printsdf/scene.h"
#include "render/cpu_renderer.h"

using namespace printsdf;

namespace {

struct ExportReport {
  bool ok = false;
  bool closed = false;
  int components = 0;
  int boundary_edges = 0;
  int nonmanifold_edges = 0;
  std::size_t vertices = 0;
  std::size_t triangles = 0;
  float volume = 0.0f;
};

ExportReport export_scene(const std::string& path, int resolution, const SceneParams& params) {
  ExportReport r;
  const auto scene = build_scene(params);
  const Aabb box = scene_bounds(params);
  const Mesh mesh = surface_nets(*scene, box, resolution);
  const MeshStats stats = analyse(mesh);
  r.vertices = mesh.vertex_count();
  r.triangles = mesh.triangle_count();
  r.boundary_edges = stats.boundary_edges;
  r.nonmanifold_edges = stats.nonmanifold_edges;
  r.components = stats.components;
  r.volume = stats.volume;
  r.closed = stats.closed;
  const std::string ext = path.size() > 4 ? path.substr(path.size() - 4) : "";
  r.ok = (ext == ".stl") ? write_stl(path, mesh) : write_obj(path, mesh);
  return r;
}

void usage() {
  std::printf(
      "PrintSDF CLI\n"
      "  printsdf_cli presets                         list the six showcase models\n"
      "  printsdf_cli demo [w h] [preset]             render to out.ppm (preset 0 = custom scene)\n"
      "  printsdf_cli eval <x> <y> <z> [preset]       print f, grad, K and the safe step\n"
      "  printsdf_cli json [preset]                   dump a scene as JSON\n"
      "  printsdf_cli save <file.json> [preset]       save the editable scene\n"
      "  printsdf_cli load <file.json>                print the scene that was loaded\n"
      "  printsdf_cli export <out.obj|out.stl> [res] [preset]   mesh export + topology report\n"
      "  printsdf_cli selftest                        full round trip + six-model gallery check\n"
      "presets: 1 sphere | 2 box | 3 dumbbell | 4 cup | 5 thin shell | 6 bridge\n");
}

SceneParams params_for(int preset) {
  SceneParams p;
  p.preset = preset;
  return p;
}

int do_presets() {
  for (int i = 0; i < static_cast<int>(Preset::kCount); ++i) {
    std::printf("  %d  %s\n", i + 1, preset_name(static_cast<Preset>(i)));
  }
  return 0;
}

int do_render(int w, int h, int preset) {
  RenderSettings settings;
  settings.width = w;
  settings.height = h;
  const auto scene = build_scene(params_for(preset));
  std::vector<unsigned char> rgb(static_cast<std::size_t>(3) * w * h, 0);
  RenderStats stats;
  render_cpu_threaded(*scene, Camera{}, settings, rgb.data(), &stats, 4);
  if (!write_ppm("out.ppm", w, h, rgb.data())) {
    std::fprintf(stderr, "cannot write out.ppm\n");
    return 1;
  }
  std::printf("wrote out.ppm (%dx%d, preset %d)\n", w, h, preset);
  return 0;
}

int do_export(const std::string& path, int resolution, int preset) {
  const ExportReport r = export_scene(path, resolution, params_for(preset));
  std::printf("export %s (preset %d): %s\n", path.c_str(), preset, r.ok ? "ok" : "FAILED");
  std::printf("  resolution   : %d^3\n  vertices     : %zu\n  triangles    : %zu\n", resolution,
              r.vertices, r.triangles);
  std::printf("  edges        : boundary %d, non-manifold %d\n", r.boundary_edges, r.nonmanifold_edges);
  std::printf("  components   : %d\n  volume       : %.6f\n  closed       : %s\n", r.components,
              r.volume, r.closed ? "yes" : "NO");
  return (r.ok && r.closed && r.components == 1 && r.volume > 0.0f) ? 0 : 1;
}

int do_selftest() {
  int failures = 0;
  auto expect = [&](bool cond, const char* what) {
    std::printf("  [%s] %s\n", cond ? "ok" : "FAIL", what);
    if (!cond) ++failures;
  };

  std::printf("selftest: scene save/load\n");
  SceneParams a;
  a.preset = 4;
  a.sphere_radius = 0.61f;
  a.blend_k = 0.23f;
  const std::string path = "selftest_scene.json";
  expect(save_scene(path, a), "save_scene writes a file");
  SceneParams b;
  expect(load_scene(path, &b), "load_scene parses it back");
  expect(b.preset == a.preset, "preset index round trips");
  expect(std::fabs(b.sphere_radius - a.sphere_radius) < 1e-4f, "parameters round trip");

  std::printf("selftest: render\n");
  const auto scene = build_scene(b);
  RenderSettings rs;
  rs.width = 160;
  rs.height = 120;
  std::vector<unsigned char> rgb(static_cast<std::size_t>(3) * rs.width * rs.height, 0);
  RenderStats stats;
  render_cpu_threaded(*scene, Camera{}, rs, rgb.data(), &stats, 4);
  int non_dark = 0;
  for (std::size_t i = 0; i < rgb.size(); i += 3) non_dark += rgb[i] > 20 ? 1 : 0;
  expect(non_dark > 0, "image is not empty");

  std::printf("selftest: six showcase models (saved to selftest_presetN.obj)\n");
  std::printf("  %-10s %8s %9s %12s %6s %10s %7s\n", "preset", "tris", "boundary", "nonmanifold",
              "comps", "volume", "closed");
  for (int i = 0; i < static_cast<int>(Preset::kCount); ++i) {
    const ExportReport r = export_scene("selftest_preset" + std::to_string(i + 1) + ".obj", 128,
                                        params_for(i + 1));
    std::printf("  %-10s %8zu %9d %12d %6d %10.5f %7s\n", preset_name(static_cast<Preset>(i)),
                r.triangles, r.boundary_edges, r.nonmanifold_edges, r.components, r.volume,
                r.closed ? "yes" : "NO");
    // A hollow shell legitimately has two boundary surfaces (outer + inner); every other
    // preset is a single solid and must be one component.
    const bool hollow = (i == static_cast<int>(Preset::kThinShell));
    expect(r.ok, "obj written");
    expect(r.triangles > 100, "has triangles");
    expect(r.closed, "watertight");
    expect(r.nonmanifold_edges == 0, "no non-manifold edges");
    expect(hollow ? (r.components == 1 || r.components == 2) : (r.components == 1),
           hollow ? "1-2 components (hollow shell)" : "single component");
    expect(r.volume > 0.0f, "outward orientation");
  }

  std::printf("selftest: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
  return failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  const std::vector<std::string> args(argv + 1, argv + argc);
  if (args.empty()) { usage(); return 0; }

  if (args[0] == "presets") return do_presets();

  if (args[0] == "demo") {
    const int w = args.size() > 2 ? std::atoi(args[1].c_str()) : 800;
    const int h = args.size() > 2 ? std::atoi(args[2].c_str()) : 600;
    const int preset = args.size() > 3 ? std::atoi(args[3].c_str()) : 0;
    return do_render(w, h, preset);
  }

  if (args[0] == "eval") {
    if (args.size() < 4) { usage(); return 1; }
    const Vec3 p(std::atof(args[1].c_str()), std::atof(args[2].c_str()), std::atof(args[3].c_str()));
    const int preset = args.size() > 4 ? std::atoi(args[4].c_str()) : 0;
    const auto scene = build_scene(params_for(preset));
    const float f = scene->eval(p);
    const Vec3 g = scene->grad(p);
    const float k = scene->lipschitz();
    std::printf("f(p)        = %+.6f  (%s)\n", f, f < 0.0f ? "inside" : "outside");
    std::printf("grad        = (%+.4f, %+.4f, %+.4f)  |grad| = %.4f\n", g.x, g.y, g.z, length(g));
    std::printf("lipschitz K = %.4f\nsafe step   = %.6f\n", k, f / k);
    return 0;
  }

  if (args[0] == "json") {
    const int preset = args.size() > 1 ? std::atoi(args[1].c_str()) : 0;
    std::printf("%s\n", scene_to_json(params_for(preset)).c_str());
    return 0;
  }

  if (args[0] == "save") {
    if (args.size() < 2) { usage(); return 1; }
    const int preset = args.size() > 2 ? std::atoi(args[2].c_str()) : 0;
    const bool ok = save_scene(args[1], params_for(preset));
    std::printf("save %s (preset %d): %s\n", args[1].c_str(), preset, ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
  }

  if (args[0] == "load") {
    if (args.size() < 2) { usage(); return 1; }
    SceneParams p;
    if (!load_scene(args[1], &p)) { std::printf("load %s: FAILED\n", args[1].c_str()); return 1; }
    std::printf("load %s: ok preset=%d mode=%d r=%.3f k=%.3f\n", args[1].c_str(), p.preset, p.mode,
                p.sphere_radius, p.blend_k);
    return 0;
  }

  if (args[0] == "export") {
    if (args.size() < 2) { usage(); return 1; }
    const int res = args.size() > 2 ? std::atoi(args[2].c_str()) : 64;
    const int preset = args.size() > 3 ? std::atoi(args[3].c_str()) : 0;
    return do_export(args[1], res, preset);
  }

  if (args[0] == "selftest") return do_selftest();

  usage();
  return 1;
}
