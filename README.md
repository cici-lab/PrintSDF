# PrintSDF

**A manufacturability-aware SDF modeling tool with in-domain defect detection and repair.**

CS440/SE440 Computer Graphics — Final Project (Option 2, difficulty ★★½).

PrintSDF turns a signed-distance-field (SDF) modeling session into something that can be
manufactured: it reports directional wall thickness, overhang candidates and feature-scale
loss *while the model is edited*, repairs thin walls and sharp tips **without leaving the
implicit representation**, and exports a triangle mesh whose closure and sliceability are
checked instead of assumed.

---

## Status - W1 (2026-11-23)

| Deliverable | State |
|---|---|
| Repository, build system, CI | done |
| SDF interface (`eval` / `grad` / `lipschitz` / `aabb` / `write_json`) | done, frozen |
| Primitives: sphere, box, plane (analytic distance and gradient) | done |
| CSG: union, intersection, subtraction, smooth union | done |
| **Interactive viewer** (Win32 window, threaded software sphere tracer) | **done** - see `docs/viewer-shot.png` |
| **Sculpting P1**: continuous drag strokes (capsule chains), brush cursor, Ctrl-invert, undo/redo | **done** |
| **Brush shapes (A)**: ball / box / plate / rod / cone sweeps, oriented by the surface normal | **done** |
| **Clay feel (C)**: inflate/deflate along the normal (smooth bulge instead of a welded blob) | **done** |
| **Sculpt loop**: orbit/zoom + keys drive radius, box size, blend width, CSG mode | **done** |
| **Six showcase models** (keys 1-6, all rotatable / savable / exportable) | **done** - see `docs/presets-grid.png` |
| **Save / load** (`scene.json`, including which preset is active) | **done** |
| **Mesh export** (dual-grid surface nets -> OBJ + STL, watertight report) | **done** |
| CPU reference renderer + CLI (render / eval / save / load / export / selftest) | done |
| GPU backend (GLSL codegen) | W2 |
| Marching Cubes exporter (M4) | W2 - surface nets is the W1 stand-in |

![interactive viewer](docs/viewer-shot.png)

Sculpting (add / carve strokes): see `docs/w2-sculpt.md`.
![sculpting](docs/sculpt-after.png)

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

Build the viewer (no external dependencies on Windows):

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DPRINTSDF_BUILD_VIEWER=ON
cmake --build build
./build/printsdf_viewer
```

**Viewer controls**

Two modes: **ORBIT** (default) and **SCULPT** (`Tab`, or hold `Space`).

| Input | Action |
|---|---|
| `Tab` / hold `Space` | toggle / temporarily enter SCULPT |
| **left drag** | SCULPT: paint a continuous stroke (ORBIT: rotate) |
| **right / middle drag** | orbit, in either mode (so you can turn while sculpting) |
| `1` / `2` | SCULPT: Build brush / Carve brush (ORBIT: preset `1`) |
| `3` | SCULPT: cycle brush shape - ball, box, plate, rod, cone |
| `4` | SCULPT: cycle feel - boolean (smooth union) or clay (inflate along the normal) |
| `Ctrl` (held) | invert the brush while painting |
| `[` / `]` | brush radius -/+ |
| `,` / `.` | stroke strength (blend width) -/+ |
| `Z` / `Ctrl+Y` | undo / redo (one drag = one undo step) |
| `X` | clear all strokes |
| `1`..`6` (ORBIT mode) | showcase presets; `0` = custom base |
| arrow keys | orbit; PageUp/PageDown zoom |
| `D` | debug stroke (9-point synthetic stroke, used by the test scripts) |
| `E` / `S` / `O` | export OBJ+STL / save scene.json / reload |
| `H` / `Esc` | help overlay / quit |

**Command line**

```bash
./build/printsdf_cli demo 800 600          # render the default scene to out.ppm
./build/printsdf_cli eval 0.6 0 0 sphere   # f, grad, K, safe step at a point
./build/printsdf_cli export out.obj 64     # mesh export + watertight/topology report
./build/printsdf_cli save scene.json       # write the editable scene
./build/printsdf_cli load scene.json       # read it back
./build/printsdf_cli selftest              # save -> load -> render -> export round trip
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
