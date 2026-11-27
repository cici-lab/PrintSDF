# Experiments (W1 onward)

Four experiments, one command each, one command for all of them (`run_all.py`).

| ID | Question | Owner |
|---|---|---|
| E1 | How much accuracy does implicit→mesh conversion cost, per feature class and resolution? | P5 |
| E2 | Which acceleration step earns the frame rate (AABB → empty-space skipping → over-relaxation)? | P2/P5 |
| E3 | How far is GPU/CPU speed-up from the theoretical peak, and why (warp divergence)? | P2/P5 |
| E4 | Is detection accurate, does repair help, and does the repaired mesh actually slice? | P4/P5 |

Conventions: fixed fixtures and tolerances stated before data collection; warm-up + 10 repeats;
report median and p95; every CSV records hardware, commit hash and parameters.
