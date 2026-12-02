#pragma once

#include <ostream>
#include <string>

#include "printsdf/sdf.h"

namespace printsdf {

class Sphere : public SdfNode {
 public:
  explicit Sphere(float radius) : radius_(radius) {}
  float eval(const Vec3& p) const override { return length(p) - radius_; }
  Vec3 grad(const Vec3& p) const override { return normalize(p); }
  float lipschitz() const override { return 1.0f; }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  float radius_;
};

class Box : public SdfNode {
 public:
  explicit Box(const Vec3& half_extents) : half_(half_extents) {}
  float eval(const Vec3& p) const override;
  Vec3 grad(const Vec3& p) const override;
  float lipschitz() const override { return 1.0f; }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  Vec3 half_;
};

class Plane : public SdfNode {
 public:
  Plane(const Vec3& normal, float offset) : n_(normalize(normal)), offset_(offset) {}
  float eval(const Vec3& p) const override { return dot(p, n_) + offset_; }
  Vec3 grad(const Vec3&) const override { return n_; }
  float lipschitz() const override { return 1.0f; }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  Vec3 n_;
  float offset_;
};

// Capsule (thick line segment): the primitive behind a continuous sculpting stroke.
class Capsule : public SdfNode {
 public:
  Capsule(const Vec3& a, const Vec3& b, float radius) : a_(a), b_(b), radius_(radius) {}
  float eval(const Vec3& p) const override;
  Vec3 grad(const Vec3& p) const override;
  float lipschitz() const override { return 1.0f; }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  Vec3 a_, b_;
  float radius_;
};

}  // namespace printsdf
