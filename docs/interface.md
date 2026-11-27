# SDF interface contract (draft, frozen at end of W1)

Everything downstream — GPU code generation, manufacturability analysis, export, the
evaluation harness — depends on these five functions. Change them only by agreement in the
group chat, and update this file in the same commit.

## Semantics

| Function | Meaning | Invariant |
|---|---|---|
| `float eval(const Vec3& p)` | signed distance from `p` to the surface | negative inside, `0` on the surface, positive outside; **conservative** (never larger than the true distance) |
| `Vec3 grad(const Vec3& p)` | gradient of the field | points outward; for exact fields `|grad| == 1`; may be zero on the medial axis |
| `float lipschitz()` | bound `K >= 1` | `|f(p) - f(q)| <= K * |p - q|` for all `p, q` |
| `Aabb aabb()` | conservative bounding box | contains every point with `f == 0` |
| `void write_json(std::ostream&)` | serialisation | schema below |

Derived helpers:

```cpp
Vec3  SdfNode::normal(p)      // normalize(grad(p))
float SdfNode::eval_scaled(p) // eval(p) / lipschitz()  <-- the safe marching step
```

**Why `eval_scaled`:** sphere tracing advances by "the distance to the nearest surface". That
is only safe if the field is a true distance (`K == 1`). Warps (twist, repeat, displacement) and
approximate primitives break that, so the bound must be divided out. Using `eval()` directly
on a warped field overshoots the surface and produces holes in the render.

## Composition rules

| Operator | Field | Lipschitz bound |
|---|---|---|
| union | `min(fA, fB)` | `max(KA, KB)` |
| intersection | `max(fA, fB)` | `max(KA, KB)` |
| subtraction (`A - B`) | `max(fA, -fB)` | `max(KA, KB)` |
| smooth union | quadratic `smin(fA, fB, k)` | `max(KA, KB)` — `smin <= min`, so still conservative |
| affine transform | `f(M^-1 (p - t))` | `K * opnorm(M^-1)` |
| twist / bend | warped domain | `K * (1 + |dtheta/ds| * R)` (implemented in W2) |

## JSON schema (version 1)

```json
{ "version": 1, "name": "s03_smooth_union",
  "root": { "type": "smooth_union", "k": 0.18,
            "a": { "type": "sphere", "radius": 0.5 },
            "b": { "type": "box", "half": [0.45, 0.12, 0.45] } } }
```

Node types: `sphere {radius}`, `box {half:[x,y,z]}`, `plane {normal:[x,y,z], offset}`,
`union {children:[...]}`, `intersection {children:[...]}`, `subtraction {a,b}`,
`smooth_union {k,a,b}`.

## Test obligations

A new primitive or operator is not done until `tests/test_core.cpp` contains:

1. an analytic distance check at three or more points (centre, surface, outside),
2. a gradient check against finite differences,
3. a Lipschitz check on a sampled pair of points,
4. an AABB containment check on surface samples.
