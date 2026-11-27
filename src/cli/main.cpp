// Minimal command-line front end. The interactive viewer arrives in W1.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "printsdf/json.h"
#include "printsdf/ops.h"
#include "printsdf/primitives.h"
#include "render/cpu_renderer.h"

using namespace printsdf;

namespace {

NodePtr make_demo_scene() {
  // A dome blended onto a slab -- smooth union only, because translations land in W1.
  auto dome = std::make_shared<Sphere>(0.52f);
  auto slab = std::make_shared<Box>(Vec3(0.70f, 0.16f, 0.70f));
  return std::make_shared<SmoothUnion>(dome, slab, 0.20f);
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
      "PrintSDF W0 CLI\n"
      "  printsdf_cli demo [width height]        render the demo scene to out.ppm\n"
      "  printsdf_cli eval <x> <y> <z> [scene]   print f, |grad|, K and the safe step\n"
      "  printsdf_cli json [scene]               dump a scene as JSON\n"
      "scenes: sphere | box | smooth | demo\n");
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
    Camera camera;
    std::vector<unsigned char> rgb(static_cast<std::size_t>(3) * w * h, 0);
    RenderStats stats;
    const auto scene = make_demo_scene();
    render_cpu(*scene, camera, settings, rgb.data(), &stats);
    if (!write_ppm("out.ppm", w, h, rgb.data())) {
      std::fprintf(stderr, "cannot write out.ppm\n");
      return 1;
    }
    std::printf("wrote out.ppm (%dx%d)\nrays=%lld evals=%lld (%.1f per ray) misses=%lld\n", w, h,
                stats.rays, stats.field_evaluations,
                stats.rays ? static_cast<double>(stats.field_evaluations) / stats.rays : 0.0,
                stats.misses);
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

  usage();
  return 1;
}
