# Shaders (W1)

The GPU backend will be generated from the scene tree at edit time:

```
Scene tree -> glsl_codegen -> #version 330 core fragment shader -> full-screen triangle
```

Files planned:

- `fullscreen.vert` — a single oversized triangle covering the viewport (no vertex buffers).
- `raymarch.frag` — sphere tracing with `step = f(p) / K`, gradient normals, one soft-shadow
  ray, five-tap AO, material ids, plus a `debugMode` branch for the manufacturability heat maps.
- `heatmap.frag` — colour ramp for thickness / overhang / feature size (fed by P4).

The CPU renderer in `src/render/cpu_renderer.cpp` is the reference implementation; the GPU
image must match it within 1e-4 per channel (that comparison is a figure in the report).
