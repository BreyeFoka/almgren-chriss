"""Draw the README charts from the CSV files in out/."""

from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

INK, MUTED, GRID = "#191919", "#666666", "#e6e6e6"
BLUE, ORANGE, AQUA = "#257de0", "#f47230", "#00b894"
plt.rcParams.update(
    {
        "font.size": 10,
        "text.color": INK,
        "axes.edgecolor": GRID,
        "axes.labelcolor": MUTED,
        "axes.titlelocation": "left",
        "axes.titleweight": "bold",
        "axes.spines.top": False,
        "axes.spines.right": False,
        "axes.grid": True,
        "axes.axisbelow": True,
        "xtick.color": MUTED,
        "ytick.color": MUTED,
        "grid.color": GRID,
        "legend.frameon": False,
        "savefig.dpi": 200,
        "savefig.bbox": "tight",
    }
)
OUT, DOCS = Path("out"), Path("docs")
DOCS.mkdir(exist_ok=True)

RAMP = ["#84b9f3", "#338ced", "#2370cd", "#0e3d7e"]  # light is patient, dark is nervous
PANELS = {"linear": "Linear impact", "root": "Square root impact"}

paths = pd.read_csv(OUT / "trajectories.csv")
fig, axes = plt.subplots(1, 2, figsize=(9, 4), sharey=True)
for ax, (impact, title) in zip(axes, PANELS.items()):
    part = paths[paths.impact == impact]
    for color, (risk, line) in zip(RAMP, part.groupby("risk_aversion")):
        ax.plot(line.day, line.holdings / 1e6, color=color, lw=2, label=f"λ = {risk:.2g}")
    ax.set_title(title)
    ax.set(xlabel="Day")
axes[0].set(ylabel="Shares left, millions")
handles, labels = axes[0].get_legend_handles_labels()
fig.legend(handles, labels, ncols=4, loc="upper center", bbox_to_anchor=(0.5, 0.0))
fig.savefig(DOCS / "trajectories.png")

frontier = pd.read_csv(OUT / "frontier.csv")
fig, ax = plt.subplots(figsize=(8, 4.2))
lines = [
    ("linear", "optimal", BLUE, "Linear impact, best plan"),
    ("root", "optimal", ORANGE, "Square root impact, best plan"),
    ("root", "linear plan", AQUA, "Square root impact, linear plan"),
]
for impact, plan, color, label in lines:
    part = frontier[(frontier.impact == impact) & (frontier.plan == plan)].sort_values("sd")
    ax.plot(part.sd / 1e6, part.expected / 1e6, color=color, lw=2, label=label)
ax.set(xlabel="Risk: standard deviation of cost, $ millions", ylabel="Expected cost, $ millions")
ax.set(xlim=(0, None), ylim=(0, 3))
ax.set_title("Less risk costs more: selling $50 million of stock in 5 days")
ax.legend(loc="upper right")
fig.savefig(DOCS / "frontier.png")

root = frontier[frontier.impact == "root"]
best = root[root.plan == "optimal"].sort_values("sd")
naive = root[root.plan == "linear plan"].sort_values("sd")
for sd in (6e5, 8e5, 1e6):
    a, b = (np.interp(sd, x.sd, x.expected) for x in (best, naive))
    print(f"at risk ${sd:,.0f}: best plan ${a:,.0f}, linear plan ${b:,.0f}, {b / a - 1:.1%} more")
