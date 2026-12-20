import os
from ast import literal_eval

import matplotlib as mpl

from plotting.common.common import DATA, save

os.environ["MPLBACKEND"] = "Agg"
import matplotlib.pyplot as plt
import matplotlib.style as style
import numpy as np

style.use("seaborn-v0_8-paper")

mpl.rcParams["hatch.linewidth"] = 2
base_url = str(DATA / "figure04/main_{}.txt")
d = {}
for g in ["ssd", "essd1", "essd2"]:
    url = base_url.format(g)
    with open(url, "r") as f:
        lines = f.readlines()
    for line in lines:
        line = line.strip().split(") [")
        key = literal_eval(line[0] + ", '" + g + "')")
        value = literal_eval("[" + line[1])
        d[key] = value
width = 0.12
blue_palette = [
    "#f7fbff",
    "#deebf7",
    "#c6dbef",
    "#9ecae1",
    "#6baed6",
    "#4292c6",
    "#2171b5",
    "#08519c",
    "#08306b",
]
red_palette = [
    "#fff5f0",
    "#fee0d2",
    "#fcbba1",
    "#fc9272",
    "#fb6a4a",
    "#ef3b2c",
    "#cb181d",
    "#a50f15",
    "#67000d",
]
green_palette = ["#edf8e9", "#c7e9c0", "#a1d99b", "#74c476", "#41ab5d", "#238b45", "#006d2c", "#00441b"]
orange_palette = [
    "#fff5eb",
    "#fee6ce",
    "#fdd0a2",
    "#fdae6b",
    "#fd8d3c",
    "#f16913",
    "#d94801",
    "#a63603",
    "#7f2704",
]
purple_palette = [
    "#f9f5ff",
    "#ece2ff",
    "#d9c7ff",
    "#c1a5ff",
    "#a884ff",
    "#8e63f1",
    "#7b4bd8",
    "#6435c9",
    "#4e1d99",
]


def spaced_arrow(ax, x, y, dx, dy, **kwargs):
    tail = ax.transData.transform((x, y))
    target = ax.transData.transform((x + dx, y + dy))
    direction = tail - target
    gap_px = 14.0 * ax.figure.dpi / 72.0
    tip = target + direction / np.linalg.norm(direction) * gap_px
    tip_data = ax.transData.inverted().transform(tip)
    return ax.arrow(x, y, tip_data[0] - x, tip_data[1] - y, **kwargs)


for i in [0, 1, 4]:
    fig, ax = plt.subplots(1, 1, figsize=(12, 6))
    tp_dict = {0: "essd1", 1: "essd2", 2: "essd3", 3: "essd4", 4: "ssd"}
    tp = tp_dict[i]
    qds = [1, 2, 4, 8, 16, 32]
    bss = [4, 8, 16, 32, 64, 128, 256]
    for j in range(len(qds)):
        res = []
        for k in bss:
            res.append(d["rw", k, qds[j], tp][0])
        ofst = 1
        if i == 0:
            cl = red_palette[j + ofst]
        elif i == 1:
            cl = orange_palette[j + ofst]
        elif i == 2:
            cl = blue_palette[j + ofst]
        elif i == 3:
            cl = purple_palette[j + ofst]
        else:
            cl = green_palette[j + ofst]
        ax.bar(
            np.arange(len(res)) - width * (len(qds) - 1) / 2 + j * width,
            np.array(res) / 1000.0,
            width=width,
            edgecolor="black",
            color=cl,
            linewidth=2,
            label="QD {}".format(qds[j]),
        )
    ax.tick_params(labelsize=30)
    ax.set_xticks(np.arange(len(res)))
    ax.set_xticklabels(bss)
    if i in [0, 1, 4]:
        ax.set_ylim([0, 3.7])
        ax.set_yticks(np.arange(0, 4, 1))
        ax.set_yticklabels([str(round(x, 1)) for x in np.arange(0, 4, 1)])
    else:
        ax.set_ylim([0, 0.37])
        ax.set_yticks(np.arange(0, 0.4, 0.1))
        ax.set_yticklabels([str(round(x, 1)) for x in np.arange(0, 0.4, 0.1)])
    ax.set_xlabel("I/O Size (KB)", fontsize=30)
    ax.set_ylabel("Throughput (GB/s)", fontsize=30)
    hds, lbs = ax.get_legend_handles_labels()
    hds = [hds[0], hds[3], hds[1], hds[4], hds[2], hds[5]]
    lbs = [lbs[0], lbs[3], lbs[1], lbs[4], lbs[2], lbs[5]]
    ax.legend(
        hds, lbs, bbox_to_anchor=(0.5, 1.02), loc=8, borderaxespad=0, ncol=3, fontsize=30, frameon=False
    )
    name_d = {0: "AM1", 1: "AL1", 2: "AM2", 3: "AL2"}
    if i < 4:
        tag = "ESSD-{}".format(name_d[i])
    else:
        tag = "SSD"
    if i in [0, 1]:
        ax.text(-0.32, 3.2, tag, fontsize=30)
    elif i in [2, 3]:
        ax.text(-0.35, 0.32, tag, fontsize=30)
    else:
        ax.text(-0.35, 3.2, tag, fontsize=30)
    twin_cl = "blue"
    for j in range(len(bss)):
        res = []
        for k in qds:
            v = d["rw", bss[j], k, tp][0] / d["w", bss[j], k, tp][0]
            if v > 1:
                v += v - 1
            res.append(v)
        if i in [0, 1, 4]:
            div = 1
        else:
            div = 10
        ax.plot(
            np.arange(j - width / 2 * (len(qds) - 1), j + width / 2 * len(qds), width),
            np.array(res) / div,
            marker="o",
            markersize=11,
            linewidth=2,
            color=twin_cl,
        )
    ax2 = ax.twinx()
    ax2.set_ylabel("Rand./Seq. Throughput", fontsize=30, color=twin_cl)
    if i in [0, 1, 4]:
        ax2.set_ylim([0, 3.7])
        ax2.set_yticks(np.arange(0, 4, 1))
    else:
        ax2.set_ylim([0, 0.37])
        ax2.set_yticks(np.arange(0, 0.4, 0.1))
    ax2.set_yticklabels(["0x", "1.0x", "1.5x", "2.0x"], color=twin_cl)
    ax2.tick_params(labelsize=30)
    maximum = max(
        [patch.get_height() for patch in ax.patches]
        + [float(np.max(line.get_ydata())) for line in ax.lines]
    )
    if maximum > ax.get_ylim()[1]:
        top = np.ceil(maximum * 1.15)
        ax.set_ylim(0, top)
        ax2.set_ylim(0, top)
        ticks = np.arange(0, top + 1)
        ax2.set_yticks(ticks)
        ax2.set_yticklabels([f"{(v + 1) / 2 if v > 1 else v:g}x" for v in ticks], color=twin_cl)
    if i in [0, 1]:
        ratios = [d["rw", bss[0], q, tp][0] / d["w", bss[0], q, tp][0] for q in qds]
        index = int(np.argmax(ratios))
        ratio = ratios[index]
        x = -width * (len(qds) - 1) / 2 + index * width
        y = 2 * ratio - 1 if ratio > 1 else ratio
        spaced_arrow(
            ax,
            x + 0.25,
            y + 0.3,
            -0.25,
            -0.3,
            head_width=0.1,
            head_length=0.1,
            linewidth=4,
            color="blue",
            length_includes_head=True,
        )
        ax.text(
            x + 0.3,
            y + (0.4 if i == 0 else 0.3),
            f"{ratio:.1f}x",
            color="blue",
            fontsize=26,
            fontweight="bold",
        )
    plt.subplots_adjust(wspace=0.35)
    save(fig, f"exp_bw_{tp}", dpi=600)
    plt.close(fig)
