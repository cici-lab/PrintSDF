# PrintSDF

**A manufacturability-aware SDF modeling tool with in-domain defect detection and repair.**

CS440/SE440 Computer Graphics — Final Project (Option 2, difficulty ★★½).

PrintSDF turns a signed-distance-field (SDF) modeling session into something that can be
manufactured: it reports directional wall thickness, overhang candidates and feature-scale
loss *while the model is edited*, repairs thin walls and sharp tips **without leaving the
implicit representation**, and exports a triangle mesh whose closure and sliceability are
checked instead of assumed.

---

## Status — W0 (2026-11-17)

| Deliverable | State |
|---|---|
| Repository, build system, directory layout | done |
| SDF interface draft (`include/printsdf/sdf.h`), frozen at end of W1 | done |
| Core primitives + CSG (sphere, box, plane, union, intersection, subtraction, smooth union) | done |
| Unit tests (analytic values, gradients, Lipschitz bounds, AABBs) | done, `ctest` green |
| CPU reference renderer (sphere tracing → PPM) | done — see docs/w0-demo.png |
| GLFW/ImGui interactive viewer | W1 |
| GPU backend (GLSL code generation) | W1 |

## Build

Requires CMake ≥ 3.20 and a C++17 compiler. No third-party dependencies for the core targets.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Windows (MinGW):

```powershell
cmake -B build -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build
ctest --test-dir build --output-on-failure
```

The interactive viewer is optional and pulls GLFW/ImGui on first configure:

```bash
cmake -B build-viewer -DPRINTSDF_BUILD_VIEWER=ON
```

## Run

```bash
./build/printsdf_cli demo                 # render a demo scene to out.ppm
./build/printsdf_cli eval 0.3 0 0         # signed distance at a point
./build/printsdf_cli eval -1.2 0.4 0      # inside is negative
./build/printsdf_cli json sphere          # dump a scene as JSON
```

## Layout

```
include/printsdf/   public SDF interface, primitives, CSG operators
src/core/           primitives, operators, JSON writer
src/render/         CPU reference renderer (sphere tracing)
src/cli/            command-line front end
tests/              unit tests (no external framework)
presets/            scene descriptions (JSON)
shaders/            GLSL backend (W1)
docs/               interface contract, module list, workflow, team notes
exp/                experiment harness (W1: E1–E4)
```

## Contracts (do not break)

1. `eval(p)` returns a **signed distance**: negative inside, positive outside, zero on the
   surface, and never over-estimates the true distance (conservative).
2. `grad(p)` is the outward normal direction; for exact fields `|grad| == 1`.
3. `lipschitz()` returns a bound `K >= 1` with `|f(p) - f(q)| <= K * |p - q|`. The safe
   marching step is `eval(p) / lipschitz()` — see `SdfNode::eval_scaled`.
4. `aabb()` must contain every surface point. Renderers and exporters rely on it.
5. `write_json()` follows the schema in `docs/interface.md`.

## Team

Five people, roles P1–P5 — see `docs/team-notes.zh.md`. Workflow rules and branch naming are
in `CONTRIBUTING.md`. Proposal and module list: `docs/proposal.pdf`, `docs/modules.md`.

## License

Course project. Third-party components are acknowledged in the final report; see
`docs/credits.md` (added when the first dependency lands).
