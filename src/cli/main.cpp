// Command-line front end: render, evaluate, save/load, export, selftest.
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

NodePtr make_demo_scene() {
  SceneParams p;
  return build_scene(p);
}

NodePtr make_named_scene(const std::string& name) {
  if (name == "sphere") return std::make_shared<Sphere>(0.6f);
  if (name == "box") return std::make_shared<Box>(Vec3(0.5f, 0.35f, 0.4f));
  if (name == "smooth") {
    return std::make_shared<SmoothUnion>(std::make_shared<Sphere>(0.5f),
                                         std::make_shared<Box>(Vec3(0.45f, 0.45f, 0.15f)), 0.2f);
  }
  return make_demo_scene();
}

void usage() {
  std::printf(
      "PrintSDF CLI\n"
      "  printsdf_cli demo [w h]                 render the default scene to out.ppm\n"
      "  printsdf_cli eval <x> <y> <z> [scene]   print f, grad, K and the safe step\n"
      "  printsdf_cli json [scene]               dump a scene as JSON\n"
      "  printsdf_cli save <file.json>           save the editable scene\n"
      "  printsdf_cli load <file.json>           print the scene that was loaded\n"
      "  printsdf_cli export <out.obj|out.stl> [res]   dual-grid mesh export + topology report\n"
      "  printsdf_cli selftest                   save/load/render/export round trip\n"
      "scenes: sphere | box | smooth | demo\n");
}

int do_export(const std::string& path, int resolution) {
  SceneParams params;
  const auto scene = build_scene(params);
  const Aabb box = scene_bounds(params);
  const Mesh mesh = surface_nets(*scene, box, resolution);
  const MeshStats stats = analyse(mesh);
  const std::string ext = path.size() > 4 ? path.substr(path.size() - 4) : "";
  const bool ok = (ext == ".stl") ? write_stl(path, mesh) : write_obj(path, mesh);
  std::printf("export %s: %s\n", path.c_str(), ok ? "ok" : "FAILED");
  std::printf("  resolution   : %d^3\n", resolution);
  std::printf("  vertices     : %zu\n", mesh.vertex_count());
  std::printf("  triangles    : %zu\n", mesh.triangle_count());
  std::printf("  edges        : %d (boundary %d, non-manifold %d)\n", stats.undirected_edges,
              stats.boundary_edges, stats.nonmanifold_edges);
  std::printf("  components   : %d\n", stats.components);
  std::printf("  volume       : %.6f\n", stats.volume);
  std::printf("  closed       : %s\n", stats.closed ? "yes" : "NO");
  return (ok && stats.closed) ? 0 : 1;
}

int do_selftest() {
  int failures = 0;
  auto expect = [&](bool cond, const char* what) {
    std::printf("  [%s] %s\n", cond ? "ok" : "FAIL", what);
    if (!cond) ++failures;
  };

  std::printf("selftest: scene save/load\n");
  SceneParams a;
  a.mode = 1;
  a.sphere_radius = 0.61f;
  a.blend_k = 0.23f;
  const std::string path = "selftest_scene.json";
  expect(save_scene(path, a), "save_scene writes a file");
  SceneParams b;
  expect(load_scene(path, &b), "load_scene parses it back");
  expect(b.mode == a.mode && std::fabs(b.sphere_radius - a.sphere_radius) < 1e-4f &&
             std::fabs(b.blend_k - a.blend_k) < 1e-4f,
         "round trip preserves parameters");

  std::printf("selftest: render\n");
  const auto scene = build_scene(b);
  RenderSettings rs;
  rs.width = 160;
  rs.height = 120;
  std::vector<unsigned char> rgb(static_cast<std::size_t>(3) * rs.width * rs.height, 0);
  RenderStats stats;
  render_cpu_threaded(*scene, Camera{}, rs, rgb.data(), &stats, 4);
  expect(stats.rays == 160LL * 120, "every pixel casts one ray");
  int non_dark = 0;
  for (std::size_t i = 0; i < rgb.size(); i += 3) non_dark += rgb[i] > 20 ? 1 : 0;
  expect(non_dark > 0, "image is not empty");

  std::printf("selftest: mesh export\n");
  const Mesh mesh = surface_nets(*scene, scene_bounds(b), 48);
  const MeshStats ms = analyse(mesh);
  expect(mesh.triangle_count() > 100, "mesh has triangles");
  expect(ms.closed, "mesh is watertight (no boundary / non-manifold edges)");
  expect(ms.volume > 0.0f, "outward orientation (positive volume)");
  expect(ms.components == 1, "single connected component");
  expect(write_obj("selftest_mesh.obj", mesh), "OBJ written");
  expect(write_stl("selftest_mesh.stl", mesh), "STL written");

  std::printf("selftest: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
  return failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  const std::vector<std::string> args(argv + 1, argv + argc);
  if (args.empty()) { usage(); return 0; }

  if (args[0] == "demo") {
    const int w = args.size() > 2 ? std::atoi(args[1].c_str()) : 800;
    const int h = args.size() > 2 ? std::atoi(args[2].c_str()) : 600;
    RenderSettings settings;
    settings.width = w;
    settings.height = h;
    std::vector<unsigned char> rgb(static_cast<std::size_t>(3) * w * h, 0);
    RenderStats stats;
    render_cpu_threaded(*make_demo_scene(), Camera{}, settings, rgb.data(), &stats, 4);
    if (!write_ppm("out.ppm", w, h, rgb.data())) { std::fprintf(stderr, "cannot write out.ppm\n"); return 1; }
    std::printf("wrote out.ppm (%dx%d)\n", w, h);
    return 0;
  }

  if (args[0] == "eval") {
    if (args.size() < 4) { usage(); return 1; }
    const Vec3 p(std::atof(args[1].c_str()), std::atof(args[2].c_str()), std::atof(args[3].c_str()));
    const auto scene = make_named_scene(args.size() > 4 ? args[4] : "demo");
    const float f = scene->eval(p);
    const Vec3 g = scene->grad(p);
    const float k = scene->lipschitz();
    std::printf("f(p)        = %+.6f  (%s)\n", f, f < 0.0f ? "inside" : "outside");
    std::printf("grad        = (%+.4f, %+.4f, %+.4f)  |grad| = %.4f\n", g.x, g.y, g.z, length(g));
    std::printf("lipschitz K = %.4f\n", k);
    std::printf("safe step   = %.6f\n", f / k);
    return 0;
  }

  if (args[0] == "json") {
    const auto scene = make_named_scene(args.size() > 1 ? args[1] : "demo");
    std::printf("%s\n", to_json(*scene).c_str());
    return 0;
  }

  if (args[0] == "save") {
    if (args.size() < 2) { usage(); return 1; }
    SceneParams p;
    const bool ok = save_scene(args[1], p);
    std::printf("save %s: %s\n", args[1].c_str(), ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
  }

  if (args[0] == "load") {
    if (args.size() < 2) { usage(); return 1; }
    SceneParams p;
    if (!load_scene(args[1], &p)) { std::printf("load %s: FAILED\n", args[1].c_str()); return 1; }
    std::printf("load %s: ok mode=%d r=%.3f half=%.3f k=%.3f\n", args[1].c_str(), p.mode,
                p.sphere_radius, p.box_half, p.blend_k);
    return 0;
  }

  if (args[0] == "export") {
    if (args.size() < 2) { usage(); return 1; }
    const int res = args.size() > 2 ? std::atoi(args[2].c_str()) : 64;
    return do_export(args[1], res);
  }

  if (args[0] == "selftest") return do_selftest();

  usage();
  return 1;
}
