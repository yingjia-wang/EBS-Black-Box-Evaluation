import csv
import math
import statistics

import numpy as np
from matplotlib import pyplot as plt
from matplotlib import style
from matplotlib.ticker import FixedFormatter, FixedLocator
from matplotlib.transforms import Bbox

from plotting.common.common import DATA, save

rows = list(csv.DictReader((DATA / "figure07/points.csv").open()))
if len(rows) != 56:
    raise ValueError("Figure 7 requires all four devices and all seven displayed intervals")
style.use("seaborn-v0_8-paper")
plt.rcParams.update({"font.family": "DejaVu Sans", "pdf.fonttype": 42, "ps.fonttype": 42})
periods = {"aws": [1000, 500, 100, 50, 20, 10, 5], "ali": [1000, 500, 100, 50, 20, 10, 5]}
devs = {"aws": ["AM1", "AM2"], "ali": ["AL1", "AL2"]}
colors = {"AM1": "red", "AM2": "blue", "AL1": "orange", "AL2": "violet"}
markers = {"AM1": "^", "AM2": "v", "AL1": "o", "AL2": "s"}
positions = [[0.08, 0.255, 0.4, 0.57], [0.58, 0.255, 0.4, 0.57]]
bounds = {"mean_ms": (0, 3.6, [0, 1, 2, 3]), "P99_ms": (0, 8.8, [0, 2, 4, 6, 8])}
for metric, (low, high, ticks) in list(bounds.items()):
    maximum = max(float(r[metric]) for r in rows)
    if maximum > high:
        step = ticks[1] - ticks[0]
        top = math.ceil(maximum * 1.1 / step) * step
        bounds[metric] = (0, top, list(np.arange(0, top + step / 2, step)))
for provider in ["aws", "ali"]:
    for res in ["BW", "IOPS"]:
        fig = plt.figure(figsize=(15.5, 7.0661764705882355))
        axes = [fig.add_axes(p) for p in positions]
        for metric, ax in zip(["mean_ms", "P99_ms"], axes):
            for dev in reversed(devs[provider]):
                pp = [
                    next(
                        (
                            p
                            for p in rows
                            if p["provider"] == provider
                            and p["resource"] == res
                            and (p["device"] == dev)
                            and (int(p["axis"]) == t)
                        )
                    )
                    for t in periods[provider]
                ]
                vals = [float(p[metric]) for p in pp]
                for p, v in zip(pp, vals):
                    assert math.isclose(
                        v,
                        statistics.mean([float(p[metric + f"_rep{i}"]) for i in [1, 2, 3]]),
                        rel_tol=1e-13,
                    )
                line = ax.plot(
                    range(len(pp)),
                    vals,
                    color=colors[dev],
                    marker=markers[dev],
                    linewidth=5,
                    markersize=16,
                    label="ESSD-" + dev,
                )[0]
                assert np.array_equal(line.get_ydata(), vals)
            low, high, ticks = bounds[metric]
            ax.set_ylim(low, high)
            ax.yaxis.set_major_locator(FixedLocator(ticks))
            ax.yaxis.set_major_formatter(FixedFormatter([f"{t:g}" for t in ticks]))
            ax.set_xlim(-0.5, len(periods[provider]) - 0.5)
            ax.set_xticks(range(len(periods[provider])))
            ax.set_xticklabels(["1K" if t == 1000 else str(t) for t in periods[provider]], fontsize=26)
            for tick in ax.get_xticklabels():
                tick.set_ha("center")
                tick.set_fontfamily("DejaVu Sans")
                tick.set_rotation(0)
            ax.tick_params(axis="y", labelsize=30, length=5, width=1)
            ax.tick_params(axis="x", length=5, width=1)
            ax.set_xlabel("Token Refilled Interval (ms)", fontsize=30)
            ax.set_ylabel(
                "Average Latency (ms)" if metric == "mean_ms" else "P99 Latency (ms)", fontsize=30
            )
            assert all((low <= float(y) <= high for line in ax.lines for y in line.get_ydata()))
        handles, labels = axes[0].get_legend_handles_labels()
        handles = handles[::-1]
        labels = labels[::-1]
        leg = fig.legend(
            handles,
            labels,
            loc="upper center",
            bbox_to_anchor=(0.52, 0.965),
            ncol=2,
            frameon=False,
            fontsize=30,
            handlelength=1.7,
            columnspacing=1.8,
            handletextpad=0.65,
            borderaxespad=0,
        )
        name = f"exp_model2_{provider}_{res.lower()}"
        export_box = Bbox.from_extents(0.0, 0.7190972222222222, 15.5, 6.938860294117645)
        save(fig, name, bbox_inches=export_box, pad_inches=0, facecolor="white")
