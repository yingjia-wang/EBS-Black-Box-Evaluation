import csv

import matplotlib
import numpy as np
from matplotlib import pyplot as plt
from matplotlib import style
from matplotlib.gridspec import GridSpec
from pypdf import PdfReader, PdfWriter
from pypdf.generic import StreamObject

from plotting.common.common import DATA, OUTPUT, save
from plotting.common.heatmap import annotate_heatmap, heatmap


def compress(path):
    # Post-export compression avoids the legacy Matplotlib/Pillow palette bug.
    reader = PdfReader(path)
    writer = PdfWriter()
    writer.clone_document_from_reader(reader)
    for i, obj in enumerate(writer._objects):
        if isinstance(obj, StreamObject) and "/Filter" not in obj:
            encoded = obj.flate_encode(level=9)
            assert encoded.get_data() == obj.get_data()
            writer._objects[i] = encoded
    writer.write(path)


points = list(csv.DictReader((DATA / "figure02/points.csv").open()))
for p in points:
    for k in p:
        if k in ["device", "rw"]:
            continue
        p[k] = int(p[k]) if k in ["bs_KiB", "iodepth", "n"] else float(p[k])
if "seaborn-paper" not in style.library:
    style.library["seaborn-paper"] = style.library["seaborn-v0_8-paper"].copy()
style.use("seaborn-v0_8-paper")

patterns = [
    ("randwrite", "Random Write"),
    ("write", "Sequential Write"),
    ("randread", "Random Read"),
    ("read", "Sequential Read"),
]
for dev, num in [("AM1", 1), ("AL1", 2)]:
    for metric in ["avg", "p99"]:
        fig = plt.figure(figsize=(14, 4))
        gs = GridSpec(1, 4, width_ratios=[1, 1, 1, 1.1])
        for i, (rw, label) in enumerate(patterns):
            ax = plt.subplot(gs[i])
            qds = [1, 2, 4, 8, 16]
            bss = [4, 16, 64, 256]
            records = [
                [
                    next(
                        (
                            p
                            for p in points
                            if p["device"] == dev
                            and p["rw"] == rw
                            and (p["iodepth"] == q)
                            and (p["bs_KiB"] == b)
                        )
                    )
                    for b in bss
                ]
                for q in qds
            ]
            ratios = np.array([[p[metric + "_ratio"] for p in row] for row in records])
            absolute_ns = np.array(
                [[p[metric + "_ESSD_ms"] * 1000000.0 for p in row] for row in records]
            )
            labels = ["I/O 4KB", "16", "64", "256"] if i == 0 else ["4", "16", "64", "256"]
            im, _ = heatmap(ratios, qds, labels, ax=ax, vmin=0, vmax=30, cmap="OrRd")
            texts = annotate_heatmap(im, valfmt="{x:.1f}x", threshold=18, data2=absolute_ns)
            if i == 0:
                ax.set_yticklabels([f"QD {q}" for q in qds], fontsize=16)
            if i == 3:
                cb = ax.figure.colorbar(im, ax=ax, ticks=np.arange(0, 31, 5), fraction=0.055)
                cb.ax.tick_params(labelsize=17)
                cb.ax.set_ylabel("ESSD/SSD Latency", rotation=-90, va="bottom", fontsize=18)
                assert cb.vmin == 0 and cb.vmax == 30
            ax.tick_params(labelsize=17)
            ax.set_xlabel(label, fontsize=18)
            assert ratios.shape == (5, 4) and np.all(ratios > 0)
            assert np.array_equal(np.asarray(im.get_array()), ratios)
            assert len(texts) == 20
            for y in range(5):
                for x in range(4):
                    text = texts[y * 4 + x]
                    assert text.get_text().split("\n")[0] == f"{ratios[y, x]:.1f}x"
                    assert text.get_position() == (x, y)
        plt.subplots_adjust(wspace=-0.01)
        name = f"exp_lat_high_essd{num}_{metric}"
        with matplotlib.rc_context({"pdf.compression": 0}):
            save(fig, name, dpi=600)
        compress(OUTPUT / f"{name}.pdf")
