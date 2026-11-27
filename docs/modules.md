# Modules and acceptance criteria

Nine modules (M0–M8) and five owners (P1–P5). "Done" below is machine-checkable; a module
without its acceptance evidence is not done.

| Module | Content | Owner | Acceptance |
|---|---|---|---|
| **M0** Foundations | CMake, dependency policy, logging, CLI, unified timing, CI | P3 | one command builds all targets; CI green on push |
| **M1** SDF core | 6 primitives, 3 Booleans, `smin`, affine transforms, domain operators (twist, repeat, mirror, onion), Lipschitz accumulation, node tree, JSON I/O | P1 | unit error `< 1e-6`; six presets evaluate; **interface frozen end of W1** |
| **M2** Renderer | GLSL generation from the tree, sphere tracing, gradient normals, soft shadows, AO, material ids, heat-map channel; CPU interpreter for cross-checking | P2 | 720p interactive `>= 30 FPS` (target 60); CPU/GPU per-pixel difference `< 1e-4` |
| **M3** Interaction | Node-tree panel, sliders, orbit camera, six presets, HUD, save/load, manufacturability panel | P3 | five-minute scripted session without failure; state restored after restart |
| **M4** Export and topology | multithreaded Marching Cubes, vertex welding, OBJ/PLY/STL, mesh statistics, topology health (closed boundary, non-manifold edges, components, boundary loops) | P3 | 128³ export `< 5 s`; closed scenes reported watertight; agreement with scikit-image `< 1e-4` |
| **M5** Analysis (I1) | directional thickness, overhang, feature-scale response, closure | P4 | thickness error `< 5%` on shells of known `t`, with resolved-area coverage reported; three pathological models detected |
| **M6** Repair (I2) | weighted thickening, two rounding implementations of the same ball opening, Lipschitz repair, before/after diff | P4 | `>= 90%` of pathological models pass; volume change `< 15%`; export stays watertight |
| **M7** Evaluation | Python harness, four experiment configurations, `run_all.py`, figure generation | P5 | one command regenerates every CSV, figure and log; hardware and commit recorded |
| **M8** Documentation | proposal, A4 report, slides, four demo recordings, credits, work split | P5 | figure list complete; two rehearsals inside the time limit |

## Critical dependency chain

```
M1 interface freeze (end of W1)
 ├── M2 renderer ──> M5 heat maps ──> M6 repair ──> E4b
 ├── M4 export  ──> E1 topology  ──> E4c slicing
 └── M3 UI      ──> demo
```

P4 is de-risked at both ends: the thickness estimator is validated against analytic shells
before M1 exists, and the fallback is triggered by the W3 checkpoint, not by a judgement in
the final week.
