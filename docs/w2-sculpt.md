# Sculpting layer (free-form add / carve strokes)

The first version only exposed three numbers (sphere radius, box size, blend width), which is
scaling, not sculpting. This iteration adds a stroke system: you point at the model and either
blob material on or carve material out, with undo and a brush size.

![before](sculpt-before.png)
![after](sculpt-after.png)

## What a stroke is

```cpp
struct Stroke {
  int   kind = 0;     // 0 = add (smooth union), 1 = carve (smooth subtraction)
  Vec3  center;       // world space
  float radius = 0.12f;
  float blend  = 0.05f;   // how softly the stroke merges with the existing surface
};
```

`build_scene()` folds the strokes onto the base model in order:

```
node = base
for each stroke:
    ball  = Translate(Sphere(stroke.radius), stroke.center)
    node  = add   ? SmoothUnion(node, ball, blend)
                   : SmoothSubtraction(node, ball, blend)
```

Everything downstream is unchanged: the same ray marcher renders it, the same dual-grid mesher
exports it, the same JSON saves it. Bounds grow to contain every stroke, so nothing gets clipped.

## Controls

| Input | Action |
|---|---|
| `F` | add a blob at the screen centre |
| `G` | carve a dent at the screen centre |
| right click / Shift + right click | add / carve at the cursor |
| `[` / `]` | brush radius -/+ |
| `Z` / `X` | undo last stroke / clear all strokes |
| arrow keys | orbit the camera (aim the centre brush) |
| PageUp / PageDown | zoom out / in |
| `1`..`6` / `0` | start from a showcase preset / the custom base |
| `E` / `S` / `O` | export OBJ+STL / save scene.json / reload |

The arrow keys matter: with the centre brush, "look at the place, press F" is enough to aim,
so sculpting does not depend on mouse picking being comfortable.

## Verification

```
printsdf_tests.exe            -> 78 checks, 0 failures
printsdf_cli selftest         -> sculpting section:
                                 [ok] add stroke increases volume
                                 [ok] add stroke stays watertight
                                 [ok] add stroke stays one component
                                 [ok] carve stroke removes volume
                                 [ok] carve stroke stays watertight
                                 [ok] scene with strokes parses
                                 [ok] stroke count / centre / kind round trip
printsdf_cli sculpt-demo out.obj 96
                              -> 2 add + 1 carve, 64,044 triangles,
                                 components 1, volume 0.9206, closed yes
```

GUI check (scripted keystrokes, screenshots above):

```
preset 1 (sphere) -> Left x4 -> F, F -> Right x7 -> F -> Down x6 -> G
HUD: "strokes: 3 add / 1 carve", 18.2 ms/frame
S -> scene.json contains 4 strokes
E -> out.obj + out.stl written
```

## Known limits (next iteration)

1. **Sphere brush only.** No capsule/plane brush, so long thin strokes need many stamps.
2. **One click = one stamp.** No drag-to-paint, so a stroke is placed at a single point.
3. **Undo pops one stroke at a time** (no redo stack).
4. **Cost grows with the number of strokes**: each stamp adds a node to the evaluation tree, so
   per-pixel work is O(strokes). Around 20-30 stamps is comfortable; hundreds would need
   flattening into a grid (`GridSdfNode`).
5. **No visual brush cursor** — you aim by the screen centre.

---

## P1 update: continuous strokes (2026-11-30)

The stamp version was too stiff: one click produced one ball, so a drag became a string of beads and
a 20-point drag created 20 scene objects. P1 replaces it with **one drag = one stroke object**.

### Data

```cpp
struct Stroke {
  int kind;                 // 0 build, 1 carve
  float radius, blend;
  std::vector<Vec3> path;   // sampled along the drag; consecutive points -> capsule segments
};
```

`build_stroke_node()` turns the path into a balanced union of `Capsule` primitives (new primitive,
analytic distance + gradient), then smooth-unions / smooth-subtracts it onto the base model.
`StrokeBuilder` (in the core library) owns the sampling rule: accept a point when the cursor moved
`0.35 x radius`, cap at 64 points per stroke.

### Interaction

- `Tab` toggles SCULPT; right/middle drag still orbits, so you never leave the sculpt loop.
- Brush cursor follows the mouse: colour = brush type, **dotted when the ray misses the surface**.
- `Ctrl` inverts (build <-> carve) for the whole stroke.
- `Z` / `Ctrl+Y` undo/redo a whole stroke; scene JSON v3 stores the full path (v2 single-point files
  still load).

### Verification (no GUI needed)

```
printsdf_tests.exe              -> 87 checks, 0 failures
printsdf_cli selftest           -> P1 section: capsule distance/inside, one drag = one stroke,
                                   nine points = eight segments, watertight, adds volume,
                                   carve removes volume, path + legacy JSON round trip,
                                   dense mouse moves thinned by spacing .... PASS (0 failures)
printsdf_cli stroke-sim out.obj 96
   one drag across 40 mouse positions
     accepted path points : 14      (26 rejected by the 0.042 spacing rule)
     capsule segments     : 13
     strokes in scene     : 1       <- the invariant: one drag, one object
     export: ok, closed = yes, volume 0.90424 -> 0.91737
     verdict: PASS (one drag -> one watertight stroke)
```

`stroke-sim` feeds 40 synthetic "mouse positions" through the *same* `StrokeBuilder` the viewer uses,
so the sampling/one-object behaviour is verified even though this machine could not launch GUI
processes during the check.

### Still open (P2/P3)

1. Flatten / Smooth brushes, `Shift`/`Alt` modifiers.
2. X-axis symmetry.
3. Drag preview at reduced resolution, brush falloff profile.
4. Node count grows with strokes; above ~256 segments strokes should be baked into a grid.
