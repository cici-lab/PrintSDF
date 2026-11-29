# W1 status (2026-11-23) - runnable framework

The acceptance criterion for this week was "I can sculpt, look, save and export".
All four steps now work in one binary on Windows, with no external dependencies.

## Verification log

```
cmake -B build -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release -DPRINTSDF_BUILD_VIEWER=ON
cmake --build build                     -> printsdf_core / printsdf_cli / printsdf_tests / printsdf_viewer
./build/printsdf_tests.exe              -> 31 checks, 0 failures
./build/printsdf_cli.exe selftest       -> 12/12 steps ok (save, load, render, export, topology)
./build/printsdf_cli.exe export out.obj 64
                                        -> 9,992 vertices / 19,980 triangles
                                           boundary edges 0, non-manifold 0, components 1
                                           volume 0.9966, closed = yes
viewer smoke test (scripted keys S, E, then A x6)
                                        -> scene.json (171 B), out.obj (1.58 MB), out.stl (2.27 MB)
                                        -> 15-16 ms/frame at 512x384 (software, 6 threads)
```

## What the four steps mean

| Step | How | Where |
|---|---|---|
| **Sculpt** | keys drive `SceneParams` (sphere radius, box size, blend width, CSG mode); the tree is rebuilt and the field re-rendered | `src/viewer/main.cpp`, `src/core/scene.cpp` |
| **Look** | threaded software sphere tracer at 512x384, GDI-stretched to the window; orbit camera | `src/render/cpu_renderer.cpp` |
| **Save** | `scene.json` written from `SceneParams` and parsed back (round trip tested) | `src/core/scene.cpp` |
| **Export** | dual-grid surface nets -> OBJ + binary STL, with a watertight/non-manifold/component report | `src/render/surface_nets.cpp` |

## Deliberate scope choices (and why)

1. **Win32 + GDI instead of GLFW/ImGui.** The team machine cannot fetch GitHub dependencies
   here, and the W1 goal is a working loop, not a shader. GLFW/ImGui plus the GLSL backend land
   in W2 together with the GPU code generation, so there is exactly one dependency change.
2. **Surface nets instead of Marching Cubes.** MC needs the 256-case table; surface nets is a
   dual-grid method that is watertight by construction and about 100 lines. It is the W1 stand-in;
   MC remains the planned production exporter (M4) and E1 compares the two error behaviours.
3. **Keys instead of sliders.** Sliders need the ImGui panel; keys already exercise the same
   parameter plumbing that the UI will drive, so no work is thrown away.

## Known gaps (next)

- `twist` and other domain operators are not in the scene yet (W2); `lipschitz` accumulation for
  warps is where the first correctness bug will appear.
- Rotation of `box_height` / non-uniform box is not exposed in the UI.
- The viewer's HUD is drawn with GDI, so it does not scale with the window.
- Export resolution is fixed at 96³ in the viewer; the CLI takes a resolution argument.

## Six showcase models (added on request)

Keys `1`..`6` in the viewer switch between six models; `0` returns to the sculptable scene.
All six are rotatable, savable and exportable. Verified with `printsdf_cli selftest` at 128^3:

| # | preset | triangles | boundary edges | non-manifold | components | volume | watertight |
|---|---|---|---|---|---|---|---|
| 1 | sphere | 144,492 | 0 | 0 | 1 | 0.90451 | yes |
| 2 | box | 177,628 | 0 | 0 | 1 | 0.55981 | yes |
| 3 | dumbbell | 160,956 | 0 | 0 | 1 | 0.15648 | yes |
| 4 | cup | 167,116 | 0 | 0 | 1 | 0.38271 | yes |
| 5 | thin shell (cut) | 135,868 | 0 | 0 | 1 | 0.10361 | yes |
| 6 | bridge | 125,416 | 0 | 0 | 1 | 0.10366 | yes |

Two defects were found by this check and fixed:

1. **Component counting was wrong.** Surface nets emits a vertex for every sign-changing cell, but
   cells that never contribute a quad leave orphan vertices; counting them inflated the component
   count (the dumbbell reported 53 components). Components are now counted over referenced vertices.
2. **The cup rim was non-manifold.** A hard subtraction leaves a razor edge, and surface nets puts
   the two sheets of that edge in the same cell (280 non-manifold edges at 64^3). The rim is now a
   smooth subtraction with k = 0.10 and the wall is thicker; at 128^3 it is clean.

A third limitation is documented rather than fixed: a *closed* hollow shell genuinely has two
boundary surfaces (outer and inner), so it reports two components by construction. That is why the
preset was cut in half - it makes the wall visible and keeps the mesh a single component.
