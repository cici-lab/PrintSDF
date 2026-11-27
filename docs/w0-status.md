# W0 status (2026-11-17)

Everything below was executed on the team machine (Windows 11, MinGW g++ 13, CMake 3.30, Ninja).

## Verification log

```
cmake -B build -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release   -> ok
cmake --build build                                                           -> 10 targets, no warnings
ctest --test-dir build --output-on-failure                                    -> 1/1 passed
./build/printsdf_tests.exe                                                     -> 33 checks, 0 failures
./build/printsdf_cli.exe demo 800 600                                         -> out.ppm, 480k rays,
                                                                                 10.0 field evals / ray,
                                                                                 404k background hits
```

## What exists

| Item | State |
|---|---|
| Repository layout, CMake, CI workflow, presets, docs | done |
| `include/printsdf/sdf.h` interface draft (`eval` / `grad` / `lipschitz` / `aabb` / `write_json`) | done, **freeze at end of W1** |
| Primitives: sphere, box, plane (analytic distance **and** analytic gradient) | done |
| Operators: union, intersection, subtraction, smooth union | done |
| Unit tests: analytic values, gradients vs finite differences, Lipschitz bound, safe-step overshoot, JSON | done (33 assertions) |
| CPU reference renderer (sphere tracing → PPM) | done |
| CLI (`demo` / `eval` / `json`) | done |
| GLFW + ImGui interactive viewer, GLSL backend | **W1** |

## Defects found during W0 (and fixed)

1. `Subtraction` was implemented as `max(-fA, fB)` (= B − A) instead of `max(fA, -fB)` (= A − B).
   The original test used two *coincident* spheres, where both expressions agree, so the test did
   not catch it; the render showed it immediately (every ray missed). Fixed, and the test now uses
   a half-space cutter plus a flipped-operand check that distinguishes the two formulas.
2. The demo scene relied on translated primitives, which do not exist yet (transforms are W2).
   Replaced with a smooth union of a sphere and a box; the W1 viewer will add transforms.

## Interface decisions to keep in mind

- `eval_scaled(p) = eval(p) / lipschitz()` is the only sanctioned marching step. Using `eval()` on a
  warped field overshoots the surface — that is the correctness bug P4 will meet first when twist
  and repeat land.
- `aabb()` must contain the surface; `SmoothUnion` pads by `k/2` because the blend pushes the
  surface outwards.
- JSON schema version 1 is documented in `docs/interface.md`; the reader is W1 work.

## Next (W1, 11/17–11/23)

1. P1: remaining primitives (cylinder, torus, capsule), affine transform node, twist/repeat/mirror/onion,
   JSON reader, **freeze the interface on Friday**.
2. P2: GLSL code generation + full-screen raymarch shader + pixel-by-pixel comparison against
   `render_cpu`.
3. P3: GLFW window, ImGui node-tree panel, save/load, HUD.
4. P4: analytic thickness fixtures (sphere shell, plate, thin rod) and the measurement definition.
5. P5: evaluation harness skeleton, `run_all.py`, dataset versioning.
