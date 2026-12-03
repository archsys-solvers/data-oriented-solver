"""Plot the CSV files of tools/nbody/run_nbody.sh (needs matplotlib only)."""
import csv, os, pathlib, sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

root = pathlib.Path(__file__).resolve().parents[2]
# NBODY_MACHINE labels the measured host on the timing figures.
res = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else root / "nbody_results" / "local"
out = res
COL = {"aos": "#34445a", "soa": "#00786e", "aosoa": "#ac4f17"}
LAB = {"aos": "AoS", "soa": "SoA", "aosoa": "AoSoA (W=8)"}

def rows(name):
    p = res / name
    if not p.exists():
        return []
    with p.open() as f:
        return list(csv.DictReader(f))

def plot_timing(kernel, title, ylabel):
    data = rows(f"sweep_{kernel}.csv")
    if not data:
        return
    fig, ax = plt.subplots(figsize=(7.2, 4.2))
    fig.subplots_adjust(left=0.14, right=0.96, bottom=0.18, top=0.76)
    fig.text(0.14, 0.94, title, fontsize=16, weight="bold", va="top")
    label = os.environ.get("NBODY_MACHINE", "")
    fig.text(0.14, 0.85, "  |  ".join(filter(None, (label, "Median time per kernel call"))),
             fontsize=10, color="#465462")
    for layout, marker, style in zip(COL, ("o", "s", "^"), ("-", "--", "-.")):
        subset = sorted((int(r["n"]), float(r["median_s"])) for r in data if r["layout"] == layout)
        sizes = [n for n, _ in subset]
        rates = [(n*n if kernel == "force" else n*120) / t / 1e9 for n, t in subset]
        ax.plot(sizes, rates, marker=marker, linestyle=style, color=COL[layout],
                linewidth=2, markersize=6, label=LAB[layout])
    ax.set(xscale="log", xlabel="Particles", ylabel=ylabel, ylim=(0, None))
    ticks = sorted({int(r["n"]) for r in data})
    ax.minorticks_off()
    ax.set_xticks(ticks, [f"{v:,}" for v in ticks], rotation=20 if len(ticks) > 6 else 0)
    ax.grid(axis="y", alpha=0.22)
    ax.set_axisbelow(True)
    ax.legend(frameon=False, ncol=3, loc="upper left", bbox_to_anchor=(0, 1.16))
    for ext in ("png", "pdf"):
        fig.savefig(out / f"fig_nbody_{kernel}.{ext}", dpi=180)
    plt.close(fig)

plt.rcParams.update({"font.size": 10, "axes.spines.top": False, "axes.spines.right": False,
                     "pdf.fonttype": 42})
plot_timing("force", "All-pairs gravity throughput", "Billion pair evaluations / s")
plot_timing("integrate", "Particle integration throughput", "Modeled useful bandwidth (GB/s)")

# ---- Figure 2: cachegrind + heapline
cg, hl = rows("cachegrind.csv"), rows("heapline.csv")
if not cg and not hl:
    sys.exit(0)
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
print("wrote", out / "fig2_cache_footprint.png")
