#include "printsdf/stroke_builder.h"

#include <algorithm>
#include <cmath>

namespace printsdf {

Vec3 StrokeBuilder::offset_point(const Vec3& p, const Vec3& n) const {
  // Add strokes sit slightly inside the surface (material grows out), carves slightly above it.
  const float offset = (stroke_.kind == 0 ? -0.30f : 0.35f) * stroke_.radius;
  return p + n * offset;
}

float StrokeBuilder::spacing() const {
  return (std::max)(0.01f, options_.spacing_factor * stroke_.radius);
}

void StrokeBuilder::begin(const Vec3& surface_point, const Vec3& normal,
                          const StrokeBuildOptions& options) {
  options_ = options;
  stroke_ = Stroke{};
  stroke_.kind = options.kind;
  stroke_.radius = options.radius;
  stroke_.blend = options.blend;
  stroke_.path.clear();
  stroke_.path.push_back(offset_point(surface_point, normal));
  rejected_ = 0;
  active_ = true;
}

bool StrokeBuilder::add(const Vec3& surface_point, const Vec3& normal) {
  if (!active_) return false;
  if (stroke_.path.size() >= options_.max_points) { ++rejected_; return false; }
  const Vec3 candidate = offset_point(surface_point, normal);
  if (length(candidate - stroke_.path.back()) < spacing()) { ++rejected_; return false; }
  stroke_.path.push_back(candidate);
  return true;
}

Stroke StrokeBuilder::finish() {
  active_ = false;
  return stroke_;
}

void StrokeBuilder::cancel() {
  active_ = false;
  stroke_ = Stroke{};
  rejected_ = 0;
}

}  // namespace printsdf
