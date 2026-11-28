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
