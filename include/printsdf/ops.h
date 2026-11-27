#pragma once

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
  float lipschitz() const override { return std::max(a_->lipschitz(), b_->lipschitz()); }
  Aabb aabb() const override { return a_->aabb(); }
  void write_json(std::ostream& os) const override;

 private:
  NodePtr a_, b_;
};

// Polynomial smooth union: smin(a,b,k) <= min(a,b), hence still conservative.
class SmoothUnion : public SdfNode {
 public:
  SmoothUnion(NodePtr a, NodePtr b, float k) : a_(std::move(a)), b_(std::move(b)), k_(k) {}
  float eval(const Vec3& p) const override;
  float lipschitz() const override { return std::max(a_->lipschitz(), b_->lipschitz()); }
  Aabb aabb() const override;
  void write_json(std::ostream& os) const override;

 private:
  NodePtr a_, b_;
  float k_;  // blend width, > 0
};

float smooth_min(float a, float b, float k);

}  // namespace printsdf
