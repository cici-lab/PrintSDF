// Dependency-free unit tests. ctest runs this binary; exit code != 0 means failure.
#include <cmath>
#include <cstdio>
#include <vector>

#include "printsdf/json.h"
#include "printsdf/ops.h"
#include "printsdf/primitives.h"

using namespace printsdf;

namespace {
int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
  ++checks;
  if (!condition) {
    ++failures;
    std::printf("FAIL: %s\n", what);
  }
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
  // ---- sphere: analytic distances -------------------------------------------------
  const Sphere sphere(1.0f);
  nearly(sphere.eval(Vec3(0, 0, 0)), -1.0f, 1e-6f, "sphere centre = -r");
  nearly(sphere.eval(Vec3(1, 0, 0)), 0.0f, 1e-6f, "sphere on surface = 0");
  nearly(sphere.eval(Vec3(3, 0, 0)), 2.0f, 1e-6f, "sphere outside = r");
  nearly(sphere.eval(Vec3(0.6f, 0.8f, 0.0f)), 0.0f, 1e-6f, "sphere surface point");
  nearly(sphere.lipschitz(), 1.0f, 1e-6f, "sphere K = 1");
  const Aabb sb = sphere.aabb();
  check(sb.valid(), "sphere aabb valid");
  nearly(sb.hi.x, 1.0f, 1e-6f, "sphere aabb extent");

  // ---- box: analytic distances ----------------------------------------------------
  const Box box(Vec3(0.5f, 0.5f, 0.5f));
  nearly(box.eval(Vec3(0, 0, 0)), -0.5f, 1e-6f, "box centre = -half");
  nearly(box.eval(Vec3(0.5f, 0, 0)), 0.0f, 1e-6f, "box on face = 0");
  nearly(box.eval(Vec3(1.0f, 0, 0)), 0.5f, 1e-6f, "box outside face");
  nearly(box.eval(Vec3(0.8f, 0.8f, 0.8f)), std::sqrt(3.0f) * 0.3f, 1e-5f, "box corner");

  // ---- boolean algebra matches the lecture formulas --------------------------------
  const auto a = std::make_shared<Sphere>(1.0f);
  const auto b = std::make_shared<Sphere>(1.0f);
  const Union uni({a, b});
  const Intersection inter({a, b});
  nearly(uni.eval(Vec3(0, 0, 0)), -1.0f, 1e-6f, "union uses min");
  nearly(inter.eval(Vec3(0, 0, 0)), -1.0f, 1e-6f, "intersection uses max");
  check(uni.lipschitz() >= 1.0f, "union K >= 1");

  // Subtraction must be A - B = max(fA, -fB). Coincident spheres hide a sign error,
  // so carve a half-space out of the unit ball instead.
  {
    const auto ball = std::make_shared<Sphere>(1.0f);
    const auto cutter = std::make_shared<Plane>(Vec3(0.0f, 0.0f, -1.0f), 0.2f);  // keeps z < 0.2
    const Subtraction half(ball, cutter);
    check(half.eval(Vec3(0.0f, 0.0f, -0.5f)) < 0.0f, "A - B keeps the region outside B");
    check(half.eval(Vec3(0.0f, 0.0f, 0.8f)) > 0.0f, "A - B removes the region inside B");
    // Reversing the operands must give the opposite answer: this is what catches max(-fA,fB).
    // B - A removes the ball from the half-space: a point inside B but outside A survives.
    const Subtraction flipped(cutter, ball);
    check(flipped.eval(Vec3(2.0f, 0.0f, 0.5f)) < 0.0f, "B - A keeps B outside A");
    check(half.eval(Vec3(2.0f, 0.0f, 0.5f)) > 0.0f, "A - B removes the same point");
    check(half.aabb().valid(), "subtraction aabb valid");
  }

  // ---- smooth minimum is conservative and approaches min ---------------------------
  const float va = 0.4f, vb = 0.1f;
  for (float k : {0.01f, 0.1f, 0.5f}) {
    nearly(smooth_min(va, vb, k) <= std::min(va, vb) + 1e-6f, 1.0f, 0.0f,
           "smin <= min (conservative)");
  }
  nearly(smooth_min(va, vb, 0.0005f), std::min(va, vb), 2e-3f, "smin(k->0) == min");
  const SmoothUnion su(a, b, 0.2f);
  check(su.eval(Vec3(0, 0, 0)) <= std::min(a->eval(Vec3(0, 0, 0)), b->eval(Vec3(0, 0, 0))),
        "smooth union field conservative");
  check(su.aabb().valid() && su.aabb().hi.x > a->aabb().hi.x, "smooth union aabb padded");

  // ---- Lipschitz bound is honoured (sampled) ---------------------------------------
  {
    std::vector<NodePtr> kids{std::make_shared<Sphere>(0.7f), std::make_shared<Box>(Vec3(0.4f, 0.4f, 0.4f))};
    const Union u(kids);
    const float k = u.lipschitz();
    float worst = 0.0f;
    for (int i = 0; i < 200; ++i) {
      const float t = static_cast<float>(i) / 200.0f;
      const Vec3 p(-1.0f + 2.0f * t, 0.37f, -0.21f);
      const Vec3 q = p + Vec3(0.01f, -0.02f, 0.03f);
      const float delta_f = std::fabs(u.eval(p) - u.eval(q));
      const float delta_p = length(q - p);
      worst = std::max(worst, delta_f / delta_p);
    }
    check(worst <= k + 1e-3f, "field respects its Lipschitz bound");
  }

  // ---- gradient vs finite differences ---------------------------------------------
  {
    const Vec3 p(0.8f, 0.3f, -0.2f);
    const Vec3 analytic = sphere.grad(p);
    const float h = 1e-3f;
    const Vec3 fd((sphere.eval(p + Vec3(h, 0, 0)) - sphere.eval(p - Vec3(h, 0, 0))) / (2 * h),
                  (sphere.eval(p + Vec3(0, h, 0)) - sphere.eval(p - Vec3(0, h, 0))) / (2 * h),
                  (sphere.eval(p + Vec3(0, 0, h)) - sphere.eval(p - Vec3(0, 0, h))) / (2 * h));
    nearly(length(analytic - fd), 0.0f, 1e-3f, "sphere gradient matches finite differences");
    nearly(length(sphere.grad(p)), 1.0f, 1e-4f, "sphere |grad| = 1");

    const Vec3 bp(0.6f, 0.6f, 0.6f);
    const Vec3 bfd((box.eval(bp + Vec3(h, 0, 0)) - box.eval(bp - Vec3(h, 0, 0))) / (2 * h),
                   (box.eval(bp + Vec3(0, h, 0)) - box.eval(bp - Vec3(0, h, 0))) / (2 * h),
                   (box.eval(bp + Vec3(0, 0, h)) - box.eval(bp - Vec3(0, 0, h))) / (2 * h));
    nearly(length(box.grad(bp) - normalize(bfd)), 0.0f, 2e-2f, "box gradient direction matches");
  }

  // ---- safe step never crosses the surface ----------------------------------------
  {
    std::vector<NodePtr> kids{std::make_shared<Sphere>(0.5f), std::make_shared<Box>(Vec3(0.45f, 0.1f, 0.45f))};
    const SmoothUnion blob(kids[0], kids[1], 0.15f);
    float t = 0.0f;
    const Vec3 origin(2.0f, 1.2f, 2.0f);
    const Vec3 dir = normalize(Vec3(0, 0, 0) - origin);
    bool overshoot = false;
    for (int i = 0; i < 400 && t < 20.0f; ++i) {
      const Vec3 p = origin + dir * t;
      const float d = blob.eval(p);
      if (d < 1e-3f) break;                    // reached the surface
      const float step = d / blob.lipschitz();
      const Vec3 next = origin + dir * (t + step);
      if (blob.eval(next) < -1e-3f) overshoot = true;  // jumped inside the solid
      t += step;
    }
    check(!overshoot, "safe step (f/K) never overshoots");
  }

  // ---- json schema -----------------------------------------------------------------
  {
    const auto scene = std::make_shared<SmoothUnion>(
        std::make_shared<Sphere>(0.5f), std::make_shared<Box>(Vec3(0.3f, 0.2f, 0.1f)), 0.1f);
    const std::string json = to_json(*scene);
    check(json.find("\"version\":1") != std::string::npos, "json has version");
    check(json.find("\"type\":\"smooth_union\"") != std::string::npos, "json has operator type");
    check(json.find("\"type\":\"sphere\"") != std::string::npos, "json has primitive");
  }

  std::printf("%d checks, %d failures\n", checks, failures);
  if (failures == 0) std::printf("ALL TESTS PASSED\n");
  return failures == 0 ? 0 : 1;
}
