# Contributing

## Branches

`main` is protected in spirit: everything lands through a pull request.

```
feature/p1-core        P1  geometry core
feature/p2-render      P2  rendering / GPU
feature/p3-ui-export   P3  interaction, export
feature/p4-manufacture P4  analysis and repair
feature/p5-eval        P5  experiments and documentation
fix/<topic>            anyone
```

Branch from `main`, keep PRs small (one module concern), and ask one teammate for review.

## Rules

1. **Interface freeze.** `include/printsdf/sdf.h` is frozen at the end of W1. Changing it
   requires a message in the group chat first; everything else can move freely.
2. **Tests stay green.** `ctest` must pass before a PR is merged. New primitive/operator = new
   analytic assertion in `tests/`.
3. **No silent scope cuts.** If a task slips by more than two days, say so at the Monday
   stand-up and cut the bonus item, never the main line.
4. **Commit style.** `feat:`, `fix:`, `docs:`, `exp:`, `chore:` prefix + short imperative line.

## Weekly rhythm

Monday 15-minute stand-up, three questions only: last week's deliverable, this week's plan,
what blocks me. Everything else goes in the issue tracker.

## Numbers must be reproducible

Anything that ends up in the report is produced by a script under `exp/` with a fixed seed,
recorded hardware and a commit hash. Hand-typed numbers are not accepted.
