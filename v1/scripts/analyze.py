#!/usr/bin/env python3
"""Summarize fanet-vaodv results: mean +/- 95% CI per configuration, plus plots.

Usage: python3 scripts/analyze.py results/<tag>/results.csv
Writes summary.csv and plots/*.png next to the input file.
"""
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

try:
    from scipy import stats

    def tcrit(n):
        return stats.t.ppf(0.975, n - 1) if n > 1 else 0.0
except ImportError:  # normal approximation
    def tcrit(n):
        return 1.96 if n > 1 else 0.0

METRICS = {
    "pdr": "Packet Delivery Ratio (%)",
    "delayMs": "Avg. end-to-end delay (ms)",
    "nrl": "Normalized routing load (ctrl pkts / delivered pkt)",
    "ctrlPackets": "AODV control packets",
    "rerr": "RERR packets (route breaks)",
    "throughputKbps": "Throughput (kbps)",
}
KEYS = ["nNodes", "mobility", "minSpeed", "maxSpeed", "alpha"]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    path = Path(sys.argv[1])
    df = pd.read_csv(path)
    rows = []
    for key, g in df.groupby(KEYS):
        row = dict(zip(KEYS, key))
        row["runs"] = len(g)
        for m in METRICS:
            mean, sd = g[m].mean(), g[m].std(ddof=1)
            row[m] = mean
            row[m + "_ci95"] = tcrit(len(g)) * sd / len(g) ** 0.5 if len(g) > 1 else 0.0
        rows.append(row)
    summary = pd.DataFrame(rows).sort_values(KEYS)
    summary.to_csv(path.parent / "summary.csv", index=False)

    pd.set_option("display.width", 200)
    cols = KEYS + ["runs", "pdr", "pdr_ci95", "delayMs", "nrl", "rerr"]
    print(summary[cols].round(3).to_string(index=False))

    # Improvement of each alpha over the alpha = 0 baseline
    base = summary[summary["alpha"] == 0].set_index(["nNodes", "mobility", "minSpeed", "maxSpeed"])
    if not base.empty:
        print("\nChange vs. standard AODV (alpha = 0):")
        for _, r in summary[summary["alpha"] > 0].iterrows():
            k = (r["nNodes"], r["mobility"], r["minSpeed"], r["maxSpeed"])
            if k not in base.index:
                continue
            b = base.loc[k]
            print(f"  n={k[0]:>3} speed={k[2]:g}-{k[3]:g} alpha={r['alpha']:<4g}"
                  f"  PDR {r['pdr'] - b['pdr']:+6.2f} pts"
                  f"  NRL {100 * (r['nrl'] / b['nrl'] - 1) if b['nrl'] else 0:+6.1f}%"
                  f"  delay {100 * (r['delayMs'] / b['delayMs'] - 1) if b['delayMs'] else 0:+6.1f}%")

    plots = path.parent / "plots"
    plots.mkdir(exist_ok=True)
    for (mob, smin, smax), g in summary.groupby(["mobility", "minSpeed", "maxSpeed"]):
        for m, label in METRICS.items():
            fig, ax = plt.subplots(figsize=(6, 4))
            for n, gn in g.groupby("nNodes"):
                ax.errorbar(gn["alpha"], gn[m], yerr=gn[m + "_ci95"], marker="o", capsize=3,
                            label=f"{n} UAVs")
            ax.set_xlabel("Velocity penalty weight alpha (0 = standard AODV)")
            ax.set_ylabel(label)
            ax.set_title(f"{mob.upper()} mobility, speed {smin:g}-{smax:g} m/s")
            ax.grid(alpha=0.3)
            ax.legend()
            fig.tight_layout()
            fig.savefig(plots / f"{m}_vs_alpha_{mob}_{smin:g}-{smax:g}.png", dpi=150)
            plt.close(fig)
    print(f"\nSummary: {path.parent / 'summary.csv'}\nPlots:   {plots}")


if __name__ == "__main__":
    main()
