import csv

import matplotlib.pyplot as plt
import numpy as np
from matplotlib import style

from plotting.common.common import DATA, args, save

style.use("seaborn-v0_8-paper")
rows = list(csv.DictReader((DATA / "figure03/timeseries.csv").open()))
colors = {"AM1": "red", "AL1": "orange", "AM2": "blue", "AL2": "violet", "SSD": "green"}
markers = {"AM1": "^", "AL1": "v", "AM2": "o", "AL2": "s", "SSD": "X"}
fig, ax = plt.subplots(figsize=(14, 6))
top = 0
for device in ["SSD", "AL2", "AM2", "AL1", "AM1"]:
    points = [r for r in rows if r["device"] == device and int(r["repetition"]) == args.gc_repetition]
    if args.gc_window == "common":
        points = [r for r in points if float(r["seconds"]) <= float(r["common_end_seconds"])]
    if not points:
        raise ValueError(f"Missing GC data: {device}, repetition {args.gc_repetition}")
    points.sort(key=lambda r: float(r["seconds"]))
    seconds = np.array([float(r["seconds"]) for r in points])
    throughput = np.array([float(r["bandwidth_Bps"]) / 1e9 for r in points])
    written = np.array([float(r["cumulative_bytes"]) for r in points])
    capacity = float(points[0]["capacity_bytes"]) / 1024**4
    label = ("SSD" if device == "SSD" else "ESSD-" + device) + f" ({capacity:g} TiB)"
    ax.plot(seconds, throughput, color=colors[device], linewidth=5, label=label)
    for boundary in range(1, int(written[-1] // 1024**4) + 1):
        index = int(np.searchsorted(written, boundary * 1024**4))
        ax.scatter(
            seconds[index], throughput[index], color=colors[device], marker=markers[device], s=200
        )
    top = max(top, float(throughput.max()))
ax.tick_params(labelsize=26)
ax.set_ylim(0, max(3.7, top * 1.1))
ax.set_xlabel("Time (s)", fontsize=26)
ax.set_ylabel("Throughput (GB/s)", fontsize=28)
handles, labels = ax.get_legend_handles_labels()
ax.legend(handles[::-1], labels[::-1], loc="best", borderaxespad=0, fontsize=24, frameon=False)
save(fig, "exp_gc", dpi=600)
