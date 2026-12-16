"""Inverse-design demos on the trained neural SDF (idea 1: from detection to action).

Three demos, all using the *already trained* 5-head neural field without retraining:

  morph    interpolate the 32-d latent codes of two scenes -> a family of in-between shapes
  thicken  freeze the network, optimise a latent code z against the predicted thickness head
           so thin regions reach a target wall thickness; geometry drift is measured with
           Chamfer distance and volume change (differentiable inverse design)
  orient   choose the print "up" direction on the unit sphere that minimises the overhang
           area fraction (angles between face normals and +up beyond 90+45 degrees)

Typical usage (from the repo root, Python with torch):

  python -m neural.design morph   --a p1_sphere --b p4_cup
  python -m neural.design thicken --scene p5_shell --target 0.085 --anchor 0
  python -m neural.design thicken --scene p4_cup --target 0.070 --anchor 0.5
  python -m neural.design orient  --scenes p3_dumbbell p4_cup p5_shell p6_bridge
  python -m neural.design all

Outputs go to exp/data/neural/design/ (git-ignored): STL meshes, a PNG per demo,
design_summary.json and design_report.md.  Everything is deterministic for a fixed seed.
"""

from __future__ import annotations

import argparse
import json
import math
import time
from pathlib import Path
from types import SimpleNamespace

import numpy as np
import torch
import torch.nn.functional as F

REPO = Path(__file__).resolve().parents[1]
DEFAULT_DATA = REPO / "exp" / "data" / "neural"


# ----------------------------------------------------------------------------------------
# model / data helpers
# ----------------------------------------------------------------------------------------

def load_model(data_dir: Path, device: str):
    from .model import ModelConfig, NeuralSDF

    ckpt = torch.load(data_dir / "model.pt", map_location=device, weights_only=False)
    model = NeuralSDF(len(ckpt["scenes"]), ModelConfig(**ckpt["model_config"]))
    model.load_state_dict(ckpt["state_dict"])
    model.to(device).eval()
    for p in model.parameters():
        p.requires_grad_(False)
    return model, ckpt


def scene_table(ckpt: dict) -> dict[str, dict]:
    return {s["name"]: s for s in ckpt["scenes"]}


def stub_for(meta: dict) -> SimpleNamespace:
    return SimpleNamespace(name=meta["name"], center=np.asarray(meta["center"], dtype=np.float32),
                           scale=float(meta["scale"]))


def load_surface(data_dir: Path, meta: dict) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Returns normalised surface points, model-unit thickness targets, known mask."""
    import pandas as pd

    df = pd.read_csv(data_dir / f"{meta['name']}_surface.csv")
    center = np.asarray(meta["center"], dtype=np.float32)
    scale = float(meta["scale"])
    xyz = df[["x", "y", "z"]].to_numpy(np.float32)
    x = (xyz - center) / scale
    t = df["normal_exit"].to_numpy(np.float32)
    known = (df["normal_resolved"].to_numpy(np.float32) > 0.5) & (t > 0)
    return x.astype(np.float32), t, known


def _decode(model, x: torch.Tensor, z: torch.Tensor) -> torch.Tensor:
    """Trunk features for a batch of normalised points with one latent code."""
    z_b = z.unsqueeze(0).expand(x.shape[0], -1)
    return model.trunk(torch.cat([z_b, model.encode(x)], dim=-1))


@torch.no_grad()
def _predict(model, meta, idx: int, z: torch.Tensor | None, verts: np.ndarray) -> dict:
    """Predict all heads at model-unit vertices (uses the latent table if z is None)."""
    center = np.asarray(meta["center"], dtype=np.float32)
    scale = float(meta["scale"])
    x = torch.as_tensor((verts.astype(np.float32) - center) / scale,
                        device=next(model.parameters()).device)
    if z is None:
        o = model(torch.full((x.shape[0],), idx, dtype=torch.long,
                             device=x.device), x)
    else:
        h = _decode(model, x, z)
        o = {
            "sdf": model.head_sdf(h).squeeze(-1),
            "thickness": F.softplus(model.head_thickness(h)).squeeze(-1),
            "medial": F.softplus(model.head_medial(h)).squeeze(-1),
            "overhang_cos": torch.tanh(model.head_overhang(h)).squeeze(-1),
        }
    return {
        "sdf": o["sdf"].cpu().numpy() * scale,
        "thickness": o["thickness"].cpu().numpy() * scale,
        "medial": o["medial"].cpu().numpy() * scale,
        "overhang_cos": o["overhang_cos"].cpu().numpy(),
    }


def extract_mesh_with_z(model, meta: dict, idx: int, z: torch.Tensor | None, res: int,
                        device: str):
    """Marching cubes on the neural field, temporarily swapping one latent row."""
    from .evaluate import extract_mesh

    if z is None:
        return extract_mesh(model, stub_for(meta), idx, res, device)
    saved = model.latents.weight.data[idx].clone()
    with torch.no_grad():
        model.latents.weight.data[idx].copy_(z.to(device))
    try:
        return extract_mesh(model, stub_for(meta), idx, res, device)
    finally:
        with torch.no_grad():
            model.latents.weight.data[idx].copy_(saved)


def _mesh_stats(model, meta, idx, z, verts, faces, target_u: float | None = None) -> dict:
    """Predicted-thickness statistics and mesh topology at a set of vertices."""
    import trimesh

    pred = _predict(model, meta, idx, z, verts)
    t = pred["thickness"]
    tri = trimesh.Trimesh(vertices=verts, faces=faces, process=False)
    out = {
        "vertices": int(len(verts)),
        "faces": int(len(faces)),
        "watertight": bool(tri.is_watertight and tri.is_winding_consistent),
        "volume": float(tri.volume),
        "thickness_min": float(t.min()),
        "thickness_p5": float(np.percentile(t, 5)),
        "thickness_median": float(np.median(t)),
        "thickness_max": float(t.max()),
    }
    if target_u is not None:
        out["frac_below_target"] = float((t < target_u).mean())
    return out


def chamfer(a, b, samples: int = 30000, seed: int = 0) -> tuple[float, float]:
    """Mean and p95 symmetric surface distance between two (verts, faces) meshes."""
    import trimesh
    from scipy.spatial import cKDTree

    ta = trimesh.Trimesh(vertices=a[0], faces=a[1], process=False)
    tb = trimesh.Trimesh(vertices=b[0], faces=b[1], process=False)
    pa, _ = trimesh.sample.sample_surface(ta, samples, seed=seed)
    pb, _ = trimesh.sample.sample_surface(tb, samples, seed=seed)
    d_ab, _ = cKDTree(pb).query(pa)
    d_ba, _ = cKDTree(pa).query(pb)
    d = np.concatenate([d_ab, d_ba])
    return float(d.mean()), float(np.percentile(d, 95))


def _save_stl(verts, faces, path: Path) -> None:
    import trimesh

    path.parent.mkdir(parents=True, exist_ok=True)
    trimesh.Trimesh(vertices=verts, faces=faces, process=False).export(path)


def _trisurf_panel(ax, verts, faces, title):
    ax.plot_trisurf(verts[:, 0], verts[:, 2], verts[:, 1], triangles=faces,
                    color="#6fa8dc", linewidth=0.08, alpha=1.0)
    ax.set_title(title, fontsize=9)
    ax.view_init(elev=20, azim=-60)
    ax.set_box_aspect((1, 1, 1))
    ax.set_axis_off()


# ----------------------------------------------------------------------------------------
# demo 1: latent interpolation (morph)
# ----------------------------------------------------------------------------------------

def run_morph(model, ckpt, data_dir: Path, out_dir: Path, a: str, b: str,
              ts=(0.0, 0.25, 0.5, 0.75, 1.0), res: int = 96, device: str = "cuda") -> dict:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    table = scene_table(ckpt)
    ia, ib = table[a], table[b]
    idx_a = ckpt["scenes"].index(ia)
    za = model.latents.weight.data[idx_a].detach().clone()
    zb = model.latents.weight.data[ckpt["scenes"].index(ib)].detach().clone()

    saved = model.latents.weight.data[idx_a].clone()
    rows, meshes = [], []
    for t in ts:
        z = (1.0 - t) * za + t * zb
        v, f = extract_mesh_with_z(model, ia, idx_a, z, res, device)
        stats = _mesh_stats(model, ia, idx_a, z, v, f)
        stats = {"t": float(t), **stats, "z_l2": float((z - za).norm().item())}
        _save_stl(v, f, out_dir / f"morph_{a}_to_{b}_t{int(round(t * 100)):02d}.stl")
        rows.append(stats)
        meshes.append((v, f))
    with torch.no_grad():
        assert torch.equal(model.latents.weight.data[idx_a], saved), "latent row was not restored"

    fig = plt.figure(figsize=(4.0 * len(ts), 4.0))
    for col, (t, (v, f)) in enumerate(zip(ts, meshes)):
        ax = fig.add_subplot(1, len(ts), col + 1, projection="3d")
        _trisurf_panel(ax, v, f, f"{a} → {b}   t = {t:.2f}")
    fig.tight_layout()
    fig.savefig(out_dir / "morph.png", dpi=150)
    plt.close(fig)

    print(f"[morph] {a} -> {b}  ({len(ts)} steps)")
    for r in rows:
        print(f"  t={r['t']:.2f}  verts {r['vertices']:6d}  vol {r['volume']:.4f}  "
              f"t(thickness) min {r['thickness_min']:.4f} med {r['thickness_median']:.4f}  "
              f"watertight {r['watertight']}")
    return {"kind": "morph", "a": a, "b": b, "res": res, "rows": rows,
            "figure": str(out_dir / "morph.png")}


# ----------------------------------------------------------------------------------------
# demo 2: differentiable inverse design (thicken thin regions by optimising z)
# ----------------------------------------------------------------------------------------

def run_thicken(model, ckpt, data_dir: Path, out_dir: Path, scene: str, target: float,
                steps: int = 600, lr: float = 0.02, anchor: float = 0.2, reg: float = 0.01,
                res: int = 96, device: str = "cuda", seed: int = 0,
                tag: str = "") -> dict:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    torch.manual_seed(seed)
    table = scene_table(ckpt)
    meta = table[scene]
    idx = ckpt["scenes"].index(meta)
    scale = float(meta["scale"])
    x_np, t_gt, known = load_surface(data_dir, meta)
    valid = np.nonzero(known)[0]
    x_all = torch.as_tensor(x_np[valid], device=device)
    x_unit = target / scale

    problem = t_gt[valid] < target                    # points that must get thicker
    anchor_mask = ~problem                            # points that should keep their surface
    prob_idx = torch.as_tensor(np.nonzero(problem)[0], device=device)
    if prob_idx.numel() == 0:
        prob_idx = torch.arange(x_all.shape[0], device=device)
    anchor_idx = torch.as_tensor(np.nonzero(anchor_mask)[0], device=device)
    use_anchor = anchor > 0 and anchor_idx.numel() > 0
    if not use_anchor and anchor > 0:
        anchor = 0.0

    z0 = model.latents.weight.data[idx].detach().clone()
    z = z0.clone().requires_grad_(True)
    opt = torch.optim.Adam([z], lr=lr)
    history = []
    B = min(4096, x_all.shape[0])
    t0 = time.time()
    for step in range(1, steps + 1):
        pick_t = prob_idx[torch.randint(0, prob_idx.numel(), (B,), device=device)]
        h = _decode(model, x_all[pick_t], z)
        t_pred = F.softplus(model.head_thickness(h)).squeeze(-1)
        loss_t = F.relu(x_unit - t_pred).pow(2).mean()
        loss_z = (z - z0).pow(2).mean()
        loss = loss_t + reg * loss_z
        loss_a = torch.zeros((), device=device)
        if use_anchor:
            pick_a = anchor_idx[torch.randint(0, anchor_idx.numel(), (B // 2,), device=device)]
            h_a = _decode(model, x_all[pick_a], z)
            f_a = model.head_sdf(h_a).squeeze(-1)
            loss_a = f_a.pow(2).mean()
            loss = loss + anchor * loss_a
        opt.zero_grad(set_to_none=True)
        loss.backward()
        opt.step()
        if step % 100 == 0 or step == 1 or step == steps:
            with torch.no_grad():
                rec = {"step": step, "loss": float(loss.item()),
                       "loss_t": float(loss_t.item()), "loss_anchor": float(loss_a.item()),
                       "loss_z": float(loss_z.item())}
            history.append(rec)
            print(f"[thicken:{scene}] step {step:4d}  loss {rec['loss']:.5f}  "
                  f"thick {rec['loss_t']:.5f}  anchor {rec['loss_anchor']:.5f}  "
                  f"z {rec['loss_z']:.5f}")

    z_opt = z.detach().clone()

    # ---- measure before (z0) and after (z_opt) on their own extracted surfaces ----
    gt_mesh = data_dir / f"{scene}_mesh.obj"
    import trimesh

    gt = trimesh.load(gt_mesh, force="mesh", process=False)
    gt_pair = (np.asarray(gt.vertices, dtype=np.float32), np.asarray(gt.faces))

    def evaluate_state(zv, label):
        v, f = extract_mesh_with_z(model, meta, idx, zv, res, device)
        stats = _mesh_stats(model, meta, idx, zv, v, f, target)
        cd_mean, cd_p95 = chamfer((v, f), gt_pair)
        stats["chamfer_to_gt_mean"] = cd_mean
        stats["chamfer_to_gt_p95"] = cd_p95
        # measured on the *new* surface: fraction of surface points still below target
        stats["label"] = label
        return v, f, stats

    v0, f0, before = evaluate_state(z0, "before")
    v1, f1, after = evaluate_state(z_opt, "after")
    before["chamfer_to_gt_mean"] = before["chamfer_to_gt_mean"]
    tag = tag or f"target{target:.3f}_anchor{anchor:.2f}"
    stl = out_dir / f"thickened_{scene}_{tag}.stl"
    _save_stl(v1, f1, stl)
    # also save the starting neural mesh for the before/after figure
    _save_stl(v0, f0, out_dir / f"thicken_{scene}_{tag}_before.stl")

    # ---- figure: 3D before/after + top-view thickness scatter ----
    pred0 = _predict(model, meta, idx, z0, v0)["thickness"]
    pred1 = _predict(model, meta, idx, z_opt, v1)["thickness"]
    lo = min(np.percentile(pred0, 5), np.percentile(pred1, 5))
    hi = max(np.percentile(pred0, 95), np.percentile(pred1, 95))
    fig = plt.figure(figsize=(10.5, 7.6))
    for col, (v, f, title) in enumerate([(v0, f0, f"{scene} before (z0)"),
                                         (v1, f1, f"{scene} after (z* = {target:.3f} u)")]):
        ax = fig.add_subplot(2, 2, col + 1, projection="3d")
        _trisurf_panel(ax, v, f, title)
    for col, (v, val, title) in enumerate([(v0, pred0, "before: predicted thickness"),
                                            (v1, pred1, "after: predicted thickness")]):
        ax = fig.add_subplot(2, 2, col + 3)
        order = np.argsort(v[:, 1])
        sc = ax.scatter(v[order, 0], v[order, 2], c=val[order], s=1.5, cmap="turbo",
                        vmin=lo, vmax=hi)
        ax.set_aspect("equal")
        ax.set_title(title, fontsize=9)
        ax.set_xlabel("x"), ax.set_ylabel("z")
        fig.colorbar(sc, ax=ax, fraction=0.046, pad=0.03, label="thickness (u)")
    fig.tight_layout()
    fig_path = out_dir / f"thicken_{scene}_{tag}.png"
    fig.savefig(fig_path, dpi=150)
    plt.close(fig)

    print(f"[thicken] {scene} target {target:.3f} u  anchor {anchor}  reg {reg}")
    print(f"  before: min {before['thickness_min']:.4f} med {before['thickness_median']:.4f} "
          f"below {before['frac_below_target']*100:.1f}%  vol {before['volume']:.4f}  "
          f"chamfer {before['chamfer_to_gt_mean']:.4f}")
    print(f"  after : min {after['thickness_min']:.4f} med {after['thickness_median']:.4f} "
          f"below {after['frac_below_target']*100:.1f}%  vol {after['volume']:.4f}  "
          f"chamfer {after['chamfer_to_gt_mean']:.4f}  wt {after['watertight']}")
    print(f"  |z* - z0| = {float((z_opt - z0).norm()):.4f}   ({time.time()-t0:.0f}s)")
    return {"kind": "thicken", "scene": scene, "target_u": target, "res": res,
            "steps": steps, "lr": lr, "anchor": anchor, "reg": reg, "seed": seed,
            "latent_drift_l2": float((z_opt - z0).norm().item()),
            "before": before, "after": after, "history": history,
            "stl": str(stl), "figure": str(fig_path)}


# ----------------------------------------------------------------------------------------
# demo 3: print-orientation search (minimise overhang area)
# ----------------------------------------------------------------------------------------

def _fibonacci_dirs(n: int) -> np.ndarray:
    i = np.arange(n, dtype=np.float64) + 0.5
    z = 1.0 - 2.0 * i / n
    r = np.sqrt(np.maximum(0.0, 1.0 - z * z))
    phi = math.pi * (1.0 + math.sqrt(5.0)) * i
    return np.stack([r * np.cos(phi), z, r * np.sin(phi)], axis=1).astype(np.float32)


def overhang_fraction(normals: np.ndarray, areas: np.ndarray, up: np.ndarray,
                      threshold_deg: float = 135.0) -> float:
    c = math.cos(math.radians(threshold_deg))
    dots = normals @ up.astype(np.float32)
    return float(areas[dots < c].sum() / max(areas.sum(), 1e-12))


def run_orient(data_dir: Path, out_dir: Path, scenes: list[str], n_dirs: int = 4096,
               threshold_deg: float = 135.0, seed: int = 0) -> dict:
    import trimesh

    rows = []
    dirs = _fibonacci_dirs(n_dirs)
    axis_dirs = np.array([[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]],
                         dtype=np.float32)
    dirs = np.concatenate([axis_dirs, dirs], axis=0)
    c = math.cos(math.radians(threshold_deg))
    for name in scenes:
        mesh = trimesh.load(data_dir / f"{name}_mesh.obj", force="mesh", process=False)
        if mesh.volume < 0:
            mesh.invert()
        normals = np.asarray(mesh.face_normals, dtype=np.float32)
        areas = np.asarray(mesh.area_faces, dtype=np.float32)
        total = float(areas.sum())
        up0 = np.array([0.0, 1.0, 0.0], dtype=np.float32)
        initial = overhang_fraction(normals, areas, up0, threshold_deg)
        # chunked matrix products: n_dirs x faces
        fracs = np.empty(dirs.shape[0], dtype=np.float64)
        for s in range(0, dirs.shape[0], 256):
            block = dirs[s:s + 256]
            dots = block @ normals.T
            risky = (dots < c) @ areas
            fracs[s:s + block.shape[0]] = risky / total
        best = int(np.argmin(fracs))
        up_best = dirs[best]
        best_frac = float(fracs[best])
        # a few good candidates for the report
        order = np.argsort(fracs)[:5]
        top = [{"up": [float(v) for v in dirs[j]], "overhang_fraction": float(fracs[j])}
               for j in order]
        rows.append({
            "scene": name, "faces": int(len(areas)), "area": total,
            "initial_up": [0.0, 1.0, 0.0], "initial_fraction": initial,
            "best_up": [float(v) for v in up_best], "best_fraction": best_frac,
            "reduction_rel": float((initial - best_frac) / max(initial, 1e-12)),
            "top5": top,
        })
        print(f"[orient] {name:14s} faces {len(areas):6d}  overhang area "
              f"{initial*100:5.1f}%  ->  {best_frac*100:5.1f}%   up=({up_best[0]:+.2f},"
              f"{up_best[1]:+.2f},{up_best[2]:+.2f})")
    return {"kind": "orient", "threshold_deg": threshold_deg, "n_dirs": n_dirs, "rows": rows}


# ----------------------------------------------------------------------------------------
# report + CLI
# ----------------------------------------------------------------------------------------

def write_report(out_dir: Path, summary: dict) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "design_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    lines = ["# Design automation demo (neural SDF)", ""]
    lines.append(f"data dir: `{summary['data_dir']}`  device: `{summary['device']}`")
    lines.append("")
    m = summary.get("morph")
    if m:
        lines += [f"## 1. Latent interpolation: {m['a']} -> {m['b']}", "",
                  "| t | verts | volume | min thickness | median thickness | watertight |",
                  "|---|---|---|---|---|---|"]
        for r in m["rows"]:
            lines.append(f"| {r['t']:.2f} | {r['vertices']} | {r['volume']:.4f} | "
                         f"{r['thickness_min']:.4f} | {r['thickness_median']:.4f} | "
                         f"{r['watertight']} |")
        lines += ["", f"figure: `{Path(m['figure']).name}`", ""]
    for ti, t in enumerate(summary.get("thicken", []), start=1):
        b, a = t["before"], t["after"]
        lines += [f"## 2.{ti} Differentiable thickening: {t['scene']} (target {t['target_u']:.3f} u)", "",
                  f"optimised 32-d latent for {t['steps']} Adam steps (lr {t['lr']}, "
                  f"anchor {t['anchor']}, reg {t['reg']})", "",
                  "| state | min | p5 | median | max | below target | volume | chamfer to GT (mean/p95) | watertight |",
                  "|---|---|---|---|---|---|---|---|---|"]
        for name, r in (("before", b), ("after", a)):
            lines.append(f"| {name} | {r['thickness_min']:.4f} | {r['thickness_p5']:.4f} | "
                         f"{r['thickness_median']:.4f} | {r['thickness_max']:.4f} | "
                         f"{r['frac_below_target']*100:.1f}% | {r['volume']:.4f} | "
                         f"{r['chamfer_to_gt_mean']:.4f} / {r['chamfer_to_gt_p95']:.4f} | "
                         f"{r['watertight']} |")
        lines += ["", f"latent drift |z* - z0| = {t['latent_drift_l2']:.4f}; "
                      f"figure: `{Path(t['figure']).name}`; stl: `{Path(t['stl']).name}`", ""]
    o = summary.get("orient")
    if o:
        lines += [f"## 3. Print orientation (overhang threshold {o['threshold_deg']:.0f} deg)", "",
                  "| scene | initial overhang area | best overhang area | reduction | best up (model frame) |",
                  "|---|---|---|---|---|"]
        for r in o["rows"]:
            up = r["best_up"]
            lines.append(f"| {r['scene']} | {r['initial_fraction']*100:.1f}% | "
                         f"{r['best_fraction']*100:.1f}% | {r['reduction_rel']*100:.1f}% | "
                         f"({up[0]:+.2f}, {up[1]:+.2f}, {up[2]:+.2f}) |")
        lines.append("")
    lines.append("Reproduce: `python -m neural.design all` (deterministic for a fixed seed).")
    (out_dir / "design_report.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def main(argv=None) -> int:
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--data-dir", default=str(DEFAULT_DATA))
    common.add_argument("--out", default=None)
    common.add_argument("--device", default="cuda" if torch.cuda.is_available() else "cpu")
    common.add_argument("--res", type=int, default=96)
    common.add_argument("--seed", type=int, default=0)

    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    pm = sub.add_parser("morph", parents=[common])
    pm.add_argument("--a", default="p1_sphere")
    pm.add_argument("--b", default="p4_cup")

    pt = sub.add_parser("thicken", parents=[common])
    pt.add_argument("--scene", default="p5_shell")
    pt.add_argument("--target", type=float, default=0.085)
    pt.add_argument("--steps", type=int, default=600)
    pt.add_argument("--lr", type=float, default=0.02)
    pt.add_argument("--anchor", type=float, default=0.2)
    pt.add_argument("--reg", type=float, default=0.01)
    pt.add_argument("--tag", default="")

    po = sub.add_parser("orient", parents=[common])
    po.add_argument("--scenes", nargs="+",
                    default=["p3_dumbbell", "p4_cup", "p5_shell", "p6_bridge"])
    po.add_argument("--n-dirs", type=int, default=4096)
    po.add_argument("--threshold-deg", type=float, default=135.0)

    pa = sub.add_parser("all", parents=[common])
    pa.add_argument("--steps", type=int, default=600)

    args = ap.parse_args(argv)
    data_dir = Path(args.data_dir)
    out_dir = Path(args.out) if args.out else data_dir / "design"
    out_dir.mkdir(parents=True, exist_ok=True)
    device = args.device

    summary_path = out_dir / "design_summary.json"
    if args.cmd != "all" and summary_path.exists():
        summary: dict = json.loads(summary_path.read_text(encoding="utf-8"))
        summary["data_dir"], summary["device"] = str(data_dir), device
    else:
        summary = {"data_dir": str(data_dir), "device": device}
    summary.setdefault("thicken", [])
    model = None
    ckpt = None
    if args.cmd in ("morph", "thicken", "all"):
        model, ckpt = load_model(data_dir, device)

    if args.cmd == "morph":
        summary["morph"] = run_morph(model, ckpt, data_dir, out_dir, args.a, args.b,
                                     res=args.res, device=device)
    elif args.cmd == "thicken":
        summary["thicken"].append(
            run_thicken(model, ckpt, data_dir, out_dir, args.scene, args.target,
                        steps=args.steps, lr=args.lr, anchor=args.anchor, reg=args.reg,
                        res=args.res, device=device, seed=args.seed, tag=args.tag))
    elif args.cmd == "orient":
        summary["orient"] = run_orient(data_dir, out_dir, args.scenes, n_dirs=args.n_dirs,
                                       threshold_deg=args.threshold_deg, seed=args.seed)
    elif args.cmd == "all":
        summary["morph"] = run_morph(model, ckpt, data_dir, out_dir, "p1_sphere", "p4_cup",
                                     res=args.res, device=device)
        summary["thicken"] = [run_thicken(model, ckpt, data_dir, out_dir, "p5_shell", 0.085,
                                          steps=args.steps, anchor=0.0, res=args.res,
                                          device=device, seed=args.seed)]
        summary["orient"] = run_orient(data_dir, out_dir,
                                       ["p3_dumbbell", "p4_cup", "p5_shell", "p6_bridge"])

    write_report(out_dir, summary)
    print(f"saved {out_dir / 'design_report.md'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
