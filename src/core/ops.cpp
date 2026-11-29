#include "printsdf/ops.h"

#include <algorithm>
#include <numeric>

namespace printsdf {

namespace {
float max_lipschitz(const std::vector<NodePtr>& nodes) {
  float k = 1.0f;
  for (const auto& n : nodes) k = std::max(k, n->lipschitz());
  return k;
}
}  // namespace

Union::Union(std::vector<NodePtr> children) : children_(std::move(children)) {
  k_ = max_lipschitz(children_);
}

float Union::eval(const Vec3& p) const {
  float d = children_.front()->eval(p);
  for (std::size_t i = 1; i < children_.size(); ++i) d = std::min(d, children_[i]->eval(p));
  return d;
}

Aabb Union::aabb() const {
  Aabb box;
  for (const auto& c : children_) box.expand(c->aabb());
  return box;
}

void Union::write_json(std::ostream& os) const {
  os << "{\"type\":\"union\",\"children\":[";
  for (std::size_t i = 0; i < children_.size(); ++i) {
    if (i) os << ",";
    children_[i]->write_json(os);
  }
  os << "]}";
}

Intersection::Intersection(std::vector<NodePtr> children) : children_(std::move(children)) {
  k_ = max_lipschitz(children_);
}

float Intersection::eval(const Vec3& p) const {
  float d = children_.front()->eval(p);
  for (std::size_t i = 1; i < children_.size(); ++i) d = std::max(d, children_[i]->eval(p));
  return d;
}

Aabb Intersection::aabb() const {
  Aabb box = children_.front()->aabb();
  for (std::size_t i = 1; i < children_.size(); ++i) {
    const Aabb b = children_[i]->aabb();
    box = {vmax(box.lo, b.lo), vmin(box.hi, b.hi)};
  }
  return box;
}

void Intersection::write_json(std::ostream& os) const {
  os << "{\"type\":\"intersection\",\"children\":[";
  for (std::size_t i = 0; i < children_.size(); ++i) {
    if (i) os << ",";
    children_[i]->write_json(os);
  }
  os << "]}";
}

void Subtraction::write_json(std::ostream& os) const {
  os << "{\"type\":\"subtraction\",\"a\":";
  a_->write_json(os);
  os << ",\"b\":";
  b_->write_json(os);
  os << "}";
}

void Translate::write_json(std::ostream& os) const {
  os << "{\"type\":\"translate\",\"offset\":[" << offset_.x << "," << offset_.y << ","
     << offset_.z << "],\"child\":";
  child_->write_json(os);
  os << "}";
}

// Quadratic polynomial smooth minimum (Inigo Quilez). Always <= min(a, b), so the field
// stays conservative: sphere tracing may take slightly smaller steps but never overshoots.
float smooth_min(float a, float b, float k) {
  if (k <= 0.0f) return std::min(a, b);
  const float h = std::clamp(0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
  return (b * (1.0f - h) + a * h) - k * h * (1.0f - h);
}

// smax(a, b, k) = -smin(-a, -b, k): a smooth maximum, still conservative for sphere tracing.
float smooth_max(float a, float b, float k) { return -smooth_min(-a, -b, k); }

float SmoothSubtraction::eval(const Vec3& p) const {
  return smooth_max(a_->eval(p), -b_->eval(p), k_);
}

void SmoothSubtraction::write_json(std::ostream& os) const {
  os << "{\"type\":\"smooth_subtraction\",\"k\":" << k_ << ",\"a\":";
  a_->write_json(os);
  os << ",\"b\":";
  b_->write_json(os);
  os << "}";
}

float SmoothUnion::eval(const Vec3& p) const { return smooth_min(a_->eval(p), b_->eval(p), k_); }

Aabb SmoothUnion::aabb() const {
  const float pad = 0.5f * k_;  // the blend can push the surface outwards by up to k/2
  Aabb box = a_->aabb();
  box.expand(b_->aabb());
  return box.expanded(pad);
}

void SmoothUnion::write_json(std::ostream& os) const {
  os << "{\"type\":\"smooth_union\",\"k\":" << k_ << ",\"a\":";
  a_->write_json(os);
  os << ",\"b\":";
  b_->write_json(os);
  os << "}";
}

}  // namespace printsdf
