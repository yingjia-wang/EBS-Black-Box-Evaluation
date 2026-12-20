import csv
import hashlib
import json
import statistics as st

import matplotlib

from plotting.common.common import DATA, OUTPUT, args

matplotlib.use("Agg")
import math

import matplotlib.pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from matplotlib.patches import Patch
from matplotlib.ticker import FuncFormatter

out = OUTPUT
name = f"task5_{args.provider.lower()}_4kb_64kb"
sources = {b: DATA / "figure11" / f"{b}KB" for b in [4, 64]}
levels = ["low", "medium", "high"]
codecs = ["none", "lz4", "zstd"]
colors = ["#4C72B0", "#DD8452", "#55A868"]
panels = {
    "Load": ("A", "load", ["INSERT"]),
    "C": ("C", "run", ["READ"]),
    "A": ("A", "run", ["READ", "UPDATE"]),
}
stats = {}
points = []
bindings = {}
for block, directory in sources.items():
    directory = directory / args.provider
    tables = {}
    index = json.loads((directory / "INDEX.json").read_text())
    for filename in ["per-run-phases.csv", "per-operation.csv"]:
        path = directory / filename
        assert hashlib.sha256(path.read_bytes()).hexdigest() == index["files"][filename]
        tables[filename] = list(csv.DictReader(path.open()))
    for panel, (workload, phase, operations) in panels.items():
        for level in levels:
            for codec in codecs:
                fields = [
                    ("Throughput", "per-run-phases.csv", "throughput_ops_sec", 1000),
                    ("CPU", "per-run-phases.csv", "cpu_us_per_successful_top_level_request", 1),
                ]
                fields += [(op, "per-operation.csv", "avg_us", 1000) for op in operations]
                for metric, table, field, divisor in fields:
                    rows = [
                        r
                        for r in tables[table]
                        if (r["dataset"], r["workload"], r["phase"], r["codec"], r["compressibility"])
                        == ("compression", workload, phase, codec, level)
                        and ("operation" not in r or r["operation"] == metric)
                    ]
                    assert sorted((int(r["repetition"]) for r in rows)) == [1, 2, 3]
                    assert all(
                        (
                            (r["client_threads"], r["block_size_bytes"], r["period_us"])
                            == ("64", str(block * 1024), "20000")
                            for r in rows
                        )
                    )
                    values = [float(r[field]) / divisor for r in rows]
                    mean = st.mean(values)
                    stats[args.provider, block, panel, level, codec, metric] = mean
                    points.append(
                        dict(
                            block_KiB=block,
                            panel=panel,
                            compressibility=level,
                            codec=codec,
                            metric=metric,
                            n=3,
                            mean=mean,
                            sample_SD=st.stdev(values),
                            CV_percent=100 * st.stdev(values) / mean if mean else None,
                            values=values,
                        )
                    )
                    if metric == "Throughput":
                        for r in rows:
                            key = (workload, level, codec, phase, r["repetition"])
                            fingerprint = (
                                r.get("software_identity") or r.get("source_sha256"),
                            ) + tuple(
                                r[k]
                                for k in [
                                    "seed",
                                    "software_file_IOPS",
                                    "software_bandwidth_Bps",
                                    "configured_delayed_write_rate_Bps",
                                    "requests",
                                ]
                            )
                            if block == 4:
                                bindings[key] = fingerprint
                            else:
                                assert bindings[key] == fingerprint
plt.rcParams.update(
    {
        "font.size": 12,
        "pdf.fonttype": 42,
        "svg.fonttype": "none",
        "hatch.linewidth": 0.75,
        "axes.spines.top": False,
        "axes.spines.right": False,
    }
)


def aligned_ticks(maximum):
    raw = max(maximum, 1e-12) * 1.06 / 4
    magnitude = 10 ** math.floor(math.log10(raw))
    step = next((x * magnitude for x in (1, 2, 2.5, 3, 4, 5, 6, 8, 10) if x * magnitude >= raw))
    return [i * step for i in range(5)]


with PdfPages(out / f"{name}.pdf") as pdf:
    for p in [args.provider]:
        fig = plt.figure(figsize=(16, 7.7))
        grid = fig.add_gridspec(
            3, 2, left=0.074, right=0.987, bottom=0.146, top=0.9, wspace=0.17, hspace=0.59
        )
        ax = []
        for row in range(3):
            axes = []
            for col in range(2):
                group = grid[row, col].subgridspec(1, 3, wspace=0.44)
                axes.extend((fig.add_subplot(group[0, k]) for k in range(3)))
            ax.append(axes)
        handles = [
            Patch(facecolor=col, edgecolor="black", linewidth=0.6, label=lab)
            for col, lab in zip(colors, ["NoCompress", "LZ4", "ZSTD"])
        ]
        latency_handles = [
            Patch(facecolor="white", edgecolor=color, linewidth=0.85, hatch="//", label=label)
            for color, label in zip(colors, ["NoCompress", "LZ4", "ZSTD"])
        ]
        for x, group_handles in [(0.32, handles), (0.72, latency_handles)]:
            fig.legend(
                handles=group_handles,
                ncol=3,
                loc="upper center",
                bbox_to_anchor=(x, 0.995),
                frameon=False,
                columnspacing=1.2,
            )
        for j, b in enumerate(sources):
            pos = [ax[-1][k].get_position() for k in [3 * j, 3 * j + 2]]
            fig.text(
                (pos[0].x0 + pos[1].x1) / 2,
                0.027,
                f"{b}KB block",
                ha="center",
                weight="bold",
                fontsize=15,
            )
        for i, (panel, (w, phase, ops)) in enumerate(panels.items()):
            pos = ax[i][0].get_position()
            fig.text(
                0.013,
                (pos.y0 + pos.y1) / 2,
                {"Load": "(a) YCSB Load", "C": "(b) YCSB C", "A": "(c) YCSB A"}[panel],
                rotation=90,
                va="center",
                ha="center",
                weight="bold",
            )
            for k, metriclist in enumerate([["Throughput"], ops, ["CPU"]]):
                vmax = max(
                    (
                        stats[p, b, panel, level, c, m]
                        for b in sources
                        for level in levels
                        for c in codecs
                        for m in metriclist
                    )
                )
                for j, b in enumerate(sources):
                    a = ax[i][3 * j + k]
                    for n, (c, col) in enumerate(zip(codecs, colors)):
                        codec_pitch = 0.26
                        centers = [li + (n - 1) * codec_pitch for li in range(3)]
                        for mi, m in enumerate(metriclist):
                            v = [stats[p, b, panel, level, c, m] for level in levels]
                            if k != 1:
                                a.bar(
                                    centers,
                                    v,
                                    width=codec_pitch,
                                    facecolor=col,
                                    edgecolor="black",
                                    linewidth=0.65,
                                    zorder=3,
                                )
                            else:
                                dual = len(metriclist) == 2
                                shift = (-0.061 if mi == 0 else 0.061) if dual else 0
                                x = [center + shift for center in centers]
                                a.bar(
                                    x,
                                    v,
                                    width=0.111 if dual else 0.242,
                                    facecolor="white",
                                    edgecolor=col,
                                    linewidth=0.85,
                                    hatch="xx" if m == "UPDATE" else "//",
                                    zorder=3,
                                )
                    a.set(
                        xlim=(-0.5, 2.5),
                        xticks=range(3),
                        xticklabels=[s.title() for s in levels],
                        ylabel=["Throughput (Kops/s)", "Avg. latency (ms)", "CPU (µs/request)"][k],
                    )
                    ticks = aligned_ticks(vmax)
                    a.set(yticks=ticks, ylim=(0, ticks[-1]))
                    a.yaxis.set_major_formatter(FuncFormatter(lambda value, _: f"{value:g}"))
                    a.grid(axis="y", color=".88", linewidth=0.5)
                    if i == 0:
                        a.set_title(["Throughput", "INSERT latency", "CPU cost"][k], fontsize=12)
                    elif k == 1:
                        a.set_title(
                            "READ latency" if panel == "C" else "READ (//)  ·  UPDATE (×)", fontsize=11
                        )
        fig.supxlabel("Data compressibility", y=0.07, fontsize=12)
        fig.savefig(out / f"{name}.png", dpi=240, facecolor="white")
        fig.savefig(out / f"{name}.svg", facecolor="white")
        pdf.savefig(fig, facecolor="white")
        plt.close(fig)

with (out / "figure11-points.csv").open("w", newline="") as f:
    writer = csv.DictWriter(f, fieldnames=list(points[0]))
    writer.writeheader()
    writer.writerows(points)

# Footprint is meaningful after the compaction barrier and a pure read phase.
with (out / "figure11-footprint.csv").open("w", newline="") as stream:
    columns = [
        "provider",
        "block_KiB",
        "compressibility",
        "codec",
        "n",
        "mean_live_sst_bytes",
        "savings_percent",
    ]
    writer = csv.DictWriter(stream, fieldnames=columns)
    writer.writeheader()
    for block, folder in sources.items():
        with (folder / args.provider / "per-run-phases.csv").open() as handle:
            reads = [r for r in csv.DictReader(handle) if r["workload"] == "C" and r["phase"] == "run"]
        for level in levels:
            for codec in codecs:
                samples = [
                    int(r["live_sst_bytes"])
                    for r in reads
                    if r["codec"] == codec and r["compressibility"] == level
                ]
                if len(samples) != 3 or min(samples) <= 0:
                    raise ValueError("Missing read-only live SST size")
                mean_size = st.mean(samples)
                if codec == "none":
                    baseline = mean_size
                writer.writerow(
                    dict(
                        provider=args.provider,
                        block_KiB=block,
                        compressibility=level,
                        codec=codec,
                        n=len(samples),
                        mean_live_sst_bytes=mean_size,
                        savings_percent=100 * (1 - mean_size / baseline),
                    )
                )
