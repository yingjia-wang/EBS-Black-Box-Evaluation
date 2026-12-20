import csv

import matplotlib as mpl
import matplotlib.pyplot as plt
import matplotlib.style as style
import numpy as np

from plotting.common.common import DATA, save

style.use("seaborn-v0_8-paper")

mpl.rcParams["hatch.linewidth"] = 2

points = list(csv.DictReader((DATA / "figure06/points.csv").open()))
series = {}
for device in ["AM1", "AM2", "AL1", "AL2"]:
    for resource in ["BW", "IOPS"]:
        rows = [p for p in points if p["device"] == device and p["resource"] == resource]
        rows.sort(key=lambda p: float(p["axis"]))
        assert len(rows) == 5
        for key, field in [("avg", "mean_ms"), ("p99", "P99_ms")]:
            series[device, resource.lower(), key] = [float(p[field]) for p in rows]
for metric in ["bw", "iops"]:
    gs = ["avg", "p99"]
    fig, axs = plt.subplots(1, 2, figsize=(15, 5))
    for i in range(len(gs)):
        ax = axs[i]
        ax.axvline(x=1.6, color="black", linestyle="--", linewidth=3)
        mkdict = {"aws1": "^", "aws2": "v", "ali1": "o", "ali2": "s"}
        lbdict = {"aws1": "ESSD-AM1", "aws2": "ESSD-AM2", "ali1": "ESSD-AL1", "ali2": "ESSD-AL2"}
        cldict = {"aws1": "red", "aws2": "blue", "ali1": "orange", "ali2": "violet"}
        for j in ["ali2", "ali1", "aws2", "aws1"]:
            data = series[{"aws1": "AM1", "aws2": "AM2", "ali1": "AL1", "ali2": "AL2"}[j], metric, gs[i]]
            ax.plot(
                np.arange(len(data)),
                data,
                color=cldict[j],
                linewidth=5,
                marker=mkdict[j],
                markersize=16,
                label=lbdict[j],
            )
        ax.tick_params(labelsize=26)
        ax.set_xticks(np.arange(len(data)))
        ax.set_xticklabels([""] * len(data))
        if i == 0:
            ax.set_yticks(np.arange(0, 10, 2))
            ax.set_yticklabels(np.arange(0, 10, 2))
            ax.set_ylim([0, 8.8])
            ax.text(
                x=0.7,
                y=7,
                s="Below {}\nBudget".format(metric.upper()),
                fontsize=25,
                color="black",
                ha="center",
                va="center",
            )
        else:
            ax.set_yticks(np.arange(0, 50, 10))
            ax.set_yticklabels(np.arange(0, 50, 10))
            ax.set_ylim([0, 44])
            ax.text(
                x=0.7,
                y=35,
                s="Below {}\nBudget".format(metric.upper()),
                fontsize=25,
                color="black",
                ha="center",
                va="center",
            )
        if i == 0:
            ax.set_ylabel("Average Latency (ms)", fontsize=26)
            hds, lbs = ax.get_legend_handles_labels()
            hds = [hds[3], hds[2], hds[1], hds[0]]
            lbs = [lbs[3], lbs[2], lbs[1], lbs[0]]
            ax.legend(
                hds,
                lbs,
                bbox_to_anchor=(1.15, 1.02),
                loc=8,
                borderaxespad=0,
                ncol=2,
                fontsize=26,
                frameon=False,
            )
        else:
            ax.set_ylabel("P99 Latency (ms)", fontsize=26)
    for axis in axs:
        maximum = max(
            float(np.max(line.get_ydata())) for line in axis.lines if len(line.get_ydata()) > 2
        )
        if maximum > axis.get_ylim()[1]:
            axis.set_ylim(0, maximum * 1.1)
    plt.subplots_adjust(wspace=0.4)
    save(fig, f"exp_model1_{metric}", dpi=600)
    plt.close(fig)
