"""Total and write-only performance at each write fraction."""

import matplotlib.pyplot as plt
import matplotlib.style as style
import numpy as np
from matplotlib.ticker import MaxNLocator

from plotting.common.common import DATA, save

style.use("seaborn-v0_8-paper")
# File suffix, displayed device, marker, total color, write color, reference tick steps.
devices = [
    ("essd1", "ESSD-AM1", "^", "red", "#fc9272", 1, 30),
    ("essd2", "ESSD-AL1", "v", "orange", "#fdae6b", 1, 30),
    ("essd3", "ESSD-AM2", "o", "blue", "#9ecae1", 0.1, 2),
    ("essd4", "ESSD-AL2", "s", "violet", "#c1a5ff", 0.1, 2),
    ("ssd", "SSD", "X", "green", "#a1d99b", 1.2, 200),
]
for resource, ylabel in [("bw", "Throughput (GB/s)"), ("iops", "IOPS (K)")]:
    fig, axes = plt.subplots(1, 5, figsize=(20, 5))
    for i, (name, label, marker, color, light, bw_step, iops_step) in enumerate(devices):
        ax = axes[i]
        step = bw_step if resource == "bw" else iops_step
        ratios, reads, writes, totals = np.loadtxt(DATA / f"figure05/{resource}_{name}.txt").T
        if not np.array_equal(ratios, np.arange(0, 101, 20)) or not np.allclose(reads + writes, totals):
            raise ValueError(f"Invalid write mix for {label}")
        # Input rates are MB/s and IOPS, respectively.
        for rates, line, tone in [(writes, "--", light), (totals, "-", color)]:
            ax.plot(
                ratios,
                rates / 1000,
                linewidth=4,
                color=tone,
                linestyle=line,
                marker=marker,
                markersize=14,
            )
        ax.tick_params(labelsize=24)
        ax.set_xticks(ratios, labels=ratios.astype(int), rotation=90)
        upper = max(step * 4.4, totals.max() / 1000 * 1.1)
        ax.set_ylim(0, upper)
        if upper > step * 4.4:
            ax.yaxis.set_major_locator(MaxNLocator(nbins=5))
        else:
            ax.set_yticks(step * np.arange(5))
        ax.text(0.62 if label == "SSD" else 0.06, 0.88, label, transform=ax.transAxes, fontsize=24)
        if i == 0:
            ax.set_ylabel(ylabel, fontsize=24)
        if i == 2:
            ax.set_xlabel("Write Ratio (%)", fontsize=24)
    plt.subplots_adjust(wspace=0.33)
    save(fig, f"exp_mix_{resource}", dpi=600)
