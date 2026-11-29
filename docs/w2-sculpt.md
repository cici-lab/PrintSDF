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
