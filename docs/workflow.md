# Workflow

## Weekly plan

| Week | Dates | Group goal | Checkpoint |
|---|---|---|---|
| W0 | 11/14–11/17 | repository, interface draft, build skeleton | empty window compiles |
| W1 | 11/17–11/23 | SDF core, minimal render loop | **M1 frozen**; camera responds |
| W2 | 11/24–11/30 | usable UI, export v1, thickness prototype | **proposal submitted 11/30** |
| W3 | 12/1–12/7 | I1 online | heat map visible; E1 complete |
| W4 | 12/8–12/12 | I2 online, experiments | repair data in hand; E2–E4b complete |
| W5 | 12/13–12/15 | consolidation | slicer recordings, figures, report draft, demo |
| — | 12/16–12/20 | rehearsal, defence, revision | **report submitted 12/20, 23:59** |

## Data rules

- Every number in the report comes from `exp/` with a fixed seed and a recorded commit hash.
- Failed runs are kept, not overwritten.
- Timings: warm up 3 frames, repeat 10 times, report median **and p95**.

## Git

Branch per owner (`feature/p1-core` …), pull request, one reviewer, `ctest` green.
`main` stays buildable at all times — the demo depends on it.
