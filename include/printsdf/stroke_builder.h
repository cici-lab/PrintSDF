#pragma once

#include <cstddef>

#include "printsdf/scene.h"

namespace printsdf {

struct StrokeBuildOptions {
  int kind = 0;                 // 0 add, 1 carve
  float radius = 0.14f;
  float blend = 0.06f;
  float spacing_factor = 0.35f; // sample when the cursor moved this * radius
  std::size_t max_points = 64;
};

// Turns a drag (a sequence of surface hits) into ONE stroke with a sampled path.
// Kept in the core library so the spacing / one-object-per-drag behaviour is testable
// without a window.
class StrokeBuilder {
 public:
  void begin(const Vec3& surface_point, const Vec3& normal, const StrokeBuildOptions& options);
  bool add(const Vec3& surface_point, const Vec3& normal);   // true if a new point was accepted
  Stroke finish();
  void cancel();

  bool active() const { return active_; }
  const Stroke& stroke() const { return stroke_; }
  std::size_t rejected() const { return rejected_; }
  float spacing() const;

 private:
  Vec3 offset_point(const Vec3& p, const Vec3& n) const;

  Stroke stroke_;
  StrokeBuildOptions options_;
  bool active_ = false;
  std::size_t rejected_ = 0;
};

}  // namespace printsdf
