#include "printsdf/primitives.h"

#include <algorithm>

namespace printsdf {

Aabb Sphere::aabb() const {
  const Vec3 r(radius_, radius_, radius_);
  return {-r, r};
}

void Sphere::write_json(std::ostream& os) const {
  os << "{\"type\":\"sphere\",\"radius\":" << radius_ << "}";
}

Aabb Box::aabb() const { return {-half_, half_}; }

void Box::write_json(std::ostream& os) const {
  os << "{\"type\":\"box\",\"half\":[" << half_.x << "," << half_.y << "," << half_.z << "]}";
}

float Box::eval(const Vec3& p) const {
  const Vec3 q = vabs(p) - half_;
  const Vec3 outside = vmax(q, Vec3(0.0f, 0.0f, 0.0f));
  return length(outside) + std::min(max_component(q), 0.0f);
}

Vec3 Box::grad(const Vec3& p) const {
  const Vec3 q = vabs(p) - half_;
  if (q.x > 0.0f || q.y > 0.0f || q.z > 0.0f) {
    const Vec3 outside = vmax(q, Vec3(0.0f, 0.0f, 0.0f));
    const float len = length(outside);
    if (len > 0.0f) {
      const Vec3 n = outside / len;
      return {n.x * (p.x < 0 ? -1.0f : 1.0f), n.y * (p.y < 0 ? -1.0f : 1.0f),
              n.z * (p.z < 0 ? -1.0f : 1.0f)};
    }
  }
  if (q.x >= q.y && q.x >= q.z) return {p.x < 0 ? -1.0f : 1.0f, 0.0f, 0.0f};
  if (q.y >= q.z) return {0.0f, p.y < 0 ? -1.0f : 1.0f, 0.0f};
  return {0.0f, 0.0f, p.z < 0 ? -1.0f : 1.0f};
}

Aabb Plane::aabb() const {
  const float inf = 1e9f;
  return {Vec3(-inf, -inf, -inf), Vec3(inf, inf, inf)};
}

void Plane::write_json(std::ostream& os) const {
  os << "{\"type\":\"plane\",\"normal\":[" << n_.x << "," << n_.y << "," << n_.z
     << "],\"offset\":" << offset_ << "}";
}

float Capsule::eval(const Vec3& p) const {
  const Vec3 pa = p - a_;
  const Vec3 ba = b_ - a_;
  const float len2 = dot(ba, ba);
  if (len2 < 1e-12f) return length(pa) - radius_;
  const float h = std::clamp(dot(pa, ba) / len2, 0.0f, 1.0f);
  return length(pa - ba * h) - radius_;
}

Vec3 Capsule::grad(const Vec3& p) const {
  const Vec3 pa = p - a_;
  const Vec3 ba = b_ - a_;
  const float len2 = dot(ba, ba);
  const float h = len2 < 1e-12f ? 0.0f : std::clamp(dot(pa, ba) / len2, 0.0f, 1.0f);
  return normalize(pa - ba * h);
}

Aabb Capsule::aabb() const {
  const Vec3 r(radius_, radius_, radius_);
  return {vmin(a_, b_) - r, vmax(a_, b_) + r};
}

void Capsule::write_json(std::ostream& os) const {
  os << "{\"type\":\"capsule\",\"a\":[" << a_.x << "," << a_.y << "," << a_.z << "],\"b\":["
     << b_.x << "," << b_.y << "," << b_.z << "],\"radius\":" << radius_ << "}";
}

}  // namespace printsdf
