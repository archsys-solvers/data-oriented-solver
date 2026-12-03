"""Plot the CSV files of tools/nbody/run_nbody.sh (needs matplotlib only)."""
import csv, pathlib, sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

root = pathlib.Path(__file__).resolve().parents[2]
# usage: plot_nbody.py [results_dir] [L1d_KiB L2_KiB L3_KiB]  (cache sizes of the measured core)
res = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else root / "nbody_results" / "local"
out = res
KIB = [int(v) for v in sys.argv[2:5]] if len(sys.argv) >= 5 else [48, 2048, 30720]
COL = {"aos": "#c0392b", "soa": "#2471a3", "aosoa": "#1e8449"}
LAB = {"aos": "AoS", "soa": "SoA", "aosoa": "AoSoA (W=8)"}

def rows(name):
    p = res / name
    if not p.exists():
        return []
    with p.open() as f:
        return list(csv.DictReader(f))

def series(data, key, layout):
    pts = sorted((int(r["n"]), float(r[key])) for r in data if r["layout"] == layout)
    return [p[0] for p in pts], [p[1] for p in pts]

plt.rcParams.update({"font.size": 10, "axes.spines.top": False, "axes.spines.right": False})

# ---- Figure 1: timing sweeps
force, integ = rows("sweep_force.csv"), rows("sweep_integrate.csv")
fig, ax = plt.subplots(1, 2, figsize=(11, 4))
for l in COL:
    x, y = series(force, "g_work_per_s", l)
    ax[0].plot(x, y, "o-", color=COL[l], label=LAB[l])
    x, y = series(integ, "useful_gb_s", l)
    ax[1].plot(x, y, "o-", color=COL[l], label=LAB[l])
ax[0].set(xscale="log", xlabel="particles N", ylabel="G interactions / s",
          title="Force kernel (all-pairs, O(N²)): compute-bound", ylim=(0, None))
ax[1].set(xscale="log", xlabel="particles N", ylabel="useful GB/s (120 B / particle)",
          title="Integrate kernel (streaming): cache → DRAM", ylim=(0, None))
# AoS footprint thresholds on the integrate plot: 48 KiB L1d, 2 MiB L2, 30 MiB L3
for size, name in [(KIB[0] * 1024, "L1d"), (KIB[1] * 1024, "L2"), (KIB[2] * 1024, "L3")]:
    n = size / 112
    ax[1].axvline(n, color="#999", lw=0.8, ls=":")
    ax[1].text(n, ax[1].get_ylim()[1] * 0.97, f" AoS fills {name}", rotation=90, va="top", fontsize=8, color="#666")
for a in ax:
    a.grid(alpha=0.25)
ax[0].legend(frameon=False)
fig.tight_layout()
fig.savefig(out / "fig1_timing.png", dpi=160)

# ---- Figure 2: cachegrind + heapline
cg, hl = rows("cachegrind.csv"), rows("heapline.csv")
fig, ax = plt.subplots(1, 3, figsize=(12, 3.8))
def bars(a, data, kernel, key, title, ylabel, scale=1.0):
    sel = [r for r in data if r["kernel"] == kernel]
    ls = [l for l in COL if any(r["layout"] == l for r in sel)]
    vals = [float(next(r for r in sel if r["layout"] == l)[key]) / scale for l in ls]
    b = a.bar([LAB[l] for l in ls], vals, color=[COL[l] for l in ls])
    a.bar_label(b, fmt="%.3g", fontsize=8)
    a.set(title=title, ylabel=ylabel)
    a.tick_params(axis="x", labelsize=8)
if cg:
    n_f = next(r["n"] for r in cg if r["kernel"] == "force")
    n_i = next(r["n"] for r in cg if r["kernel"] == "integrate")
    bars(ax[0], cg, "force", "d1_misses", f"force N={n_f}: simulated L1d misses", "misses (millions)", 1e6)
    bars(ax[1], cg, "integrate", "ll_misses", f"integrate N={n_i}: simulated LL misses", "misses (millions)", 1e6)
if hl:
    sel = [r for r in hl if r["kernel"] == "integrate"]
    labels = [LAB[r["layout"]].replace(" (W=8)", "") + ("\nsplit" if r["split"] == "1" else "") for r in sel]
    cols = [COL[r["layout"]] for r in sel]
    b = ax[2].bar(labels, [int(r["peak_heap_bytes"]) / 1e6 for r in sel], color=cols)
    for patch, r in zip(b, sel):
        if r["split"] == "1":
            patch.set_hatch("//"); patch.set_edgecolor("white")
    ax[2].bar_label(b, fmt="%.0f", fontsize=8)
    ax[2].set(title=f'heapline peak heap, N={sel[0]["n"]}', ylabel="MB")
    ax[2].tick_params(axis="x", labelsize=8)
fig.tight_layout()
fig.savefig(out / "fig2_cache_footprint.png", dpi=160)
print("wrote", out / "fig1_timing.png", out / "fig2_cache_footprint.png")
