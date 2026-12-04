#pragma once

#include <cmath>
#include <ostream>
#include <vector>

#include "printsdf/sdf.h"

namespace printsdf {

// Hard CSG: union = min, intersection = max, subtraction = max(fA, -fB).
// All three keep the field conservative; the Lipschitz bound is the largest child bound.
class Union : public SdfNode {
 public:
  explicit Union(std::vector<NodePtr> children);
  float eval(const Vec3& p) const override;
  SdfSample sample(const Vec3& p) const override;
  float lipschitz() const override { return k_; }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  std::vector<NodePtr> children_;
  float k_ = 1.0f;
};

class Intersection : public SdfNode {
 public:
  explicit Intersection(std::vector<NodePtr> children);
  float eval(const Vec3& p) const override;
  SdfSample sample(const Vec3& p) const override;
  float lipschitz() const override { return k_; }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  std::vector<NodePtr> children_;
  float k_ = 1.0f;
};

class Subtraction : public SdfNode {
 public:
  Subtraction(NodePtr a, NodePtr b) : a_(std::move(a)), b_(std::move(b)) {}
  // A - B = max(fA, -fB): outside when outside A, or inside the removed part B.
  float eval(const Vec3& p) const override { return std::max(a_->eval(p), -b_->eval(p)); }
  SdfSample sample(const Vec3& p) const override;
  float lipschitz() const override { return std::max(a_->lipschitz(), b_->lipschitz()); }
  Aabb aabb() const override { return a_->aabb(); }
  void write_json(std::ostream& os) const override;

 private:
  NodePtr a_, b_;
};

// Translation wrapper: d(p) = child(p - offset). Keeps the child's Lipschitz bound.
class Translate : public SdfNode {
 public:
  Translate(NodePtr child, const Vec3& offset) : child_(std::move(child)), offset_(offset) {}
  float eval(const Vec3& p) const override { return child_->eval(p - offset_); }
  Vec3 grad(const Vec3& p) const override { return child_->grad(p - offset_); }
  SdfSample sample(const Vec3& p) const override { return child_->sample(p - offset_); }
  float lipschitz() const override { return child_->lipschitz(); }
  Aabb aabb() const override {
    const Aabb b = child_->aabb();
    return {b.lo + offset_, b.hi + offset_};
  }
  void write_json(std::ostream& os) const override;

 private:
  NodePtr child_;
  Vec3 offset_;
};

// Runtime ownership label: stamps material/source ids onto every sample from the subtree.
// The outermost tag wins, which lets a whole stroke share one id without tagging each capsule.
class AttributeTag : public SdfNode {
 public:
  AttributeTag(NodePtr child, int material, int source)
      : child_(std::move(child)), material_(material), source_(source) {}
  float eval(const Vec3& p) const override { return child_->eval(p); }
  Vec3 grad(const Vec3& p) const override { return child_->grad(p); }
  SdfSample sample(const Vec3& p) const override {
    SdfSample s = child_->sample(p);
    s.material = material_;
    s.source = source_;
    return s;
  }
  float lipschitz() const override { return child_->lipschitz(); }
  Aabb aabb() const override { return child_->aabb(); }
  // Tags are runtime metadata; the serialized tree keeps the schema unchanged.
  void write_json(std::ostream& os) const override { child_->write_json(os); }

 private:
  NodePtr child_;
  int material_;
  int source_;
};

// Smooth subtraction: A - B with a rounded crease (smax of fA and -fB).
class SmoothSubtraction : public SdfNode {
 public:
  SmoothSubtraction(NodePtr a, NodePtr b, float k) : a_(std::move(a)), b_(std::move(b)), k_(k) {}
  float eval(const Vec3& p) const override;
  SdfSample sample(const Vec3& p) const override;
  float lipschitz() const override { return std::max(a_->lipschitz(), b_->lipschitz()); }
  Aabb aabb() const override { return a_->aabb(); }
  void write_json(std::ostream& os) const override;

 private:
  NodePtr a_, b_;
  float k_;
};

// Polynomial smooth union: smin(a,b,k) <= min(a,b), hence still conservative.
class SmoothUnion : public SdfNode {
 public:
  SmoothUnion(NodePtr a, NodePtr b, float k) : a_(std::move(a)), b_(std::move(b)), k_(k) {}
  float eval(const Vec3& p) const override;
  SdfSample sample(const Vec3& p) const override;
  float lipschitz() const override { return std::max(a_->lipschitz(), b_->lipschitz()); }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  NodePtr a_, b_;
  float k_;  // blend width, > 0
};

// Oriented frame: d(p) = child((x,y,z) local coords), local = (dot(p-o,ex), dot(p-o,ey), dot(p-o,ez)).
// A rotation is an isometry, so the child's Lipschitz bound is unchanged.
class Frame : public SdfNode {
 public:
  Frame(NodePtr child, const Vec3& origin, const Vec3& ex, const Vec3& ey, const Vec3& ez)
      : child_(std::move(child)), origin_(origin), ex_(ex), ey_(ey), ez_(ez) {}
  float eval(const Vec3& p) const override { return child_->eval(to_local(p)); }
  Vec3 grad(const Vec3& p) const override { return to_world(child_->grad(to_local(p))); }
  SdfSample sample(const Vec3& p) const override { return child_->sample(to_local(p)); }
  float lipschitz() const override { return child_->lipschitz(); }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  Vec3 to_local(const Vec3& p) const {
    const Vec3 d = p - origin_;
    return Vec3(dot(d, ex_), dot(d, ey_), dot(d, ez_));
  }
  Vec3 to_world(const Vec3& v) const { return ex_ * v.x + ey_ * v.y + ez_ * v.z; }

  NodePtr child_;
  Vec3 origin_, ex_, ey_, ez_;
};

// Spherical offset (rounding): d(p) = child(p) - radius. Exact and still 1-Lipschitz.
class Round : public SdfNode {
 public:
  Round(NodePtr child, float radius) : child_(std::move(child)), radius_(radius) {}
  float eval(const Vec3& p) const override { return child_->eval(p) - radius_; }
  SdfSample sample(const Vec3& p) const override {
    SdfSample s = child_->sample(p);
    s.distance -= radius_;
    return s;
  }
  float lipschitz() const override { return child_->lipschitz(); }
  Aabb aabb() const override { return child_->aabb().expanded(radius_); }
  void write_json(std::ostream& os) const override;

 private:
  NodePtr child_;
  float radius_;
};

// Clay / inflate brush: pushes the surface out by `amount` inside the brush tube, smoothly.
//   f'(p) = f(p) - amount * max(0, 1 - |brush(p)| / falloff)
// Negative amount digs in (same brush, inverted).
class Inflate : public SdfNode {
 public:
  Inflate(NodePtr base, NodePtr brush, float amount, float falloff)
      : base_(std::move(base)), brush_(std::move(brush)), amount_(amount),
        falloff_((std::max)(falloff, 1e-4f)) {}
  float eval(const Vec3& p) const override;
  SdfSample sample(const Vec3& p) const override;
  float lipschitz() const override {
    return base_->lipschitz() + std::fabs(amount_) / falloff_;
  }
  Aabb aabb() const override { return base_->aabb().expanded(std::fabs(amount_) + 1e-3f); }
  void write_json(std::ostream& os) const override;

 private:
  NodePtr base_, brush_;
  float amount_, falloff_;
};

float smooth_min(float a, float b, float k);
float smooth_max(float a, float b, float k);

}  // namespace printsdf
