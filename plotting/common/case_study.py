import csv
import math
import statistics as st

import matplotlib

from plotting.common.common import DATA, OUTPUT, args

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.patches import Patch
from matplotlib.ticker import FuncFormatter, MaxNLocator

P = [
    r
    for r in csv.DictReader((DATA / "case-study/main-phases.csv").open())
    if r["provider"] == args.provider
]
Q = [
    r
    for r in csv.DictReader((DATA / "case-study/main-operations.csv").open())
    if r["provider"] == args.provider
]
SCHEMES = ["rocksdb", "calcspar", "dual_1s", "dual_20ms", "dual_5ms"]
COLOR = dict(zip(SCHEMES, ["#4C72B0", "#DD8452", "#C44E52", "#55A868", "#8172B3"]))
HATCH = dict(zip(SCHEMES, ["//", "\\\\", "xx", "|||||", ""]))
LABEL = dict(zip(SCHEMES, ["R", "RC", "RE(1s)", "RE(20ms)", "RE(5ms)"]))
SECOND = {"A": "UPDATE", "B": "UPDATE", "D": "INSERT", "E": "INSERT", "F": "UPDATE"}
rows = []


def values(source, metric, **filter):
    return [float(r[metric]) for r in source if all((r[k] == v for k, v in filter.items()))]


def point(fig, scheme, group, metric, unit, v):
    rows.append(
        dict(
            figure=fig,
            provider=args.provider,
            scheme=scheme,
            group=group,
            metric=metric,
            unit=unit,
            n=len(v),
            mean=st.mean(v),
            sample_SD=st.stdev(v),
            CV_percent=100 * st.stdev(v) / st.mean(v) if st.mean(v) else None,
            values=v,
        )
    )


def fmt(x):
    if abs(x) >= 100:
        return f"{x:.0f}"
    if abs(x) >= 10:
        return f"{x:.1f}"
    return f"{x:.2g}"


def bar(ax, x, v, scheme, width, filled=False, base=0, negative=False, numeric=True):
    m = st.mean(v)
    ax.bar(
        x,
        -m if negative else m,
        width,
        bottom=base,
        facecolor=COLOR[scheme] if filled else "white",
        edgecolor="black" if filled else COLOR[scheme],
        hatch="" if filled else HATCH[scheme],
        linewidth=0.45 if filled else 0.8,
        zorder=2,
    )
    if numeric:
        ax.annotate(
            fmt(m),
            (x, base - m if negative else base + m),
            xytext=(0, -2 if negative else 2),
            textcoords="offset points",
            rotation=90,
            ha="center",
            va="top" if negative else "bottom",
            fontsize=6.8,
        )
    return m


def legend(fig, filled=False, y=0.985, ncol=5, font=6.8):
    fig.legend(
        handles=[
            Patch(
                facecolor=COLOR[k] if filled else "white",
                edgecolor="black" if filled else COLOR[k],
                hatch="" if filled else HATCH[k],
                lw=0.6,
                label=LABEL[k],
            )
            for k in SCHEMES
        ],
        loc="upper center",
        bbox_to_anchor=(0.52, y),
        ncol=ncol,
        frameon=False,
        fontsize=font,
        columnspacing=0.7,
        handletextpad=0.3,
        handlelength=1.3,
        labelspacing=0.2,
        borderaxespad=0,
    )


def style(ax, nbins=4):
    ax.tick_params(length=2.4, pad=1.5)
    ax.yaxis.set_major_locator(MaxNLocator(nbins=nbins, prune="upper"))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda x, p: f"{x:g}"))


def export(fig, name):
    from plotting.common.common import save

    save(fig, name, tight=False, dpi=300)


def throughput():
    fig = plt.figure(figsize=(3.5, 1.88))
    unit_width = (0.99 - 0.1 - 0.062) / 7
    axes = [
        fig.add_axes([0.1, 0.18, unit_width, 0.68]),
        fig.add_axes([0.1 + unit_width + 0.062, 0.18, unit_width * 6, 0.68]),
    ]
    offset = np.linspace(-0.3, 0.3, 5)
    top = 0
    for j, ax in enumerate(axes):
        wls = ["Load"] if j == 0 else list("ABCDEF")
        for wi, wl in enumerate(wls):
            for scheme, x in zip(SCHEMES, offset + wi):
                f = dict(scheme=scheme, phase="load" if j == 0 else "run")
                if j:
                    f["workload"] = wl
                v = [z / 1000 for z in values(P, "throughput_ops_sec", **f)]
                assert len(v) == (18 if j == 0 else 3)
                top = max(top, bar(ax, x, v, scheme, 0.14, True, numeric=False))
                point("fig08", scheme, wl, "throughput", "Kops/s", v)
        ax.set(
            xticks=range(len(wls)),
            xticklabels=wls,
            xlim=(-0.5, len(wls) - 0.5),
            ylabel="Throughput (Kops/s)",
        )
        style(ax, 3)
        ax.yaxis.labelpad = 1.0
        if j == 1:
            ax.set_ylabel("")
    for ax in axes:
        ax.set_ylim(0, top * 1.12)
    pixel_widths = [
        abs(ax.transData.transform((0.14, 0))[0] - ax.transData.transform((0, 0))[0]) for ax in axes
    ]
    assert abs(pixel_widths[0] - pixel_widths[1]) < 1e-10, "LOAD_RUN_BAR_PHYSICAL_WIDTH_DIFFERS"
    legend(fig, True)
    export(fig, "task4_throughput")


def nice_top(data_max, n_step):
    raw = data_max / n_step
    mag = 10 ** math.floor(math.log10(raw))
    step = next((z * mag for z in [1, 2, 2.5, 3, 5, 10] if z * mag * n_step >= data_max - 1e-12))
    return (step * n_step, step)


def load():
    fig = plt.figure(figsize=(3.5, 2.16))
    boxes = [(0.085, 0.33, 0.18, 0.54), (0.447, 0.33, 0.18, 0.54), (0.809, 0.33, 0.18, 0.54)]
    for j, ((x, y, w, h), (metric, scale, label)) in enumerate(
        zip(
            boxes,
            [
                ("avg_us", 0.001, "Average Latency (ms)"),
                ("P99_us", 0.001, "P99 Latency (ms)"),
                ("max_us", 1e-06, "Maximum Latency (s)"),
            ],
        )
    ):
        ax = fig.add_axes([x, y, w, h])
        top = 0
        for k, scheme in enumerate(SCHEMES):
            v = [z * scale for z in values(Q, metric, scheme=scheme, phase="load", operation="INSERT")]
            assert len(v) == 18
            top = max(top, bar(ax, k, v, scheme, 0.58))
            point("fig09", scheme, "Load", metric, label.split("(")[-1][:-1], v)
        top_tick, step = nice_top(top, 4)
        ax.set(xlim=(-0.5, 4.5), ylim=(0, top_tick * 1.1), ylabel=label, xlabel="(" + chr(97 + j) + ")")
        style(ax, 4)
        ax.set_xticks(range(5), [LABEL[scheme] for scheme in SCHEMES], rotation=90)
        ax.set_yticks([step * i for i in range(5)])
        ax.yaxis.labelpad = 1.0
        ax.tick_params(axis="x", labelsize=6.8)
    legend(fig)
    export(fig, "task4_load_latency")


def run(metric, name):
    fig = plt.figure(figsize=(2.28, 2.13))
    ax = fig.add_axes([0.185, 0.12, 0.8, 0.86])
    scale = 1e-06 if metric == "max_us" else 0.001
    unit = "s" if metric == "max_us" else "ms"
    ml = {"avg_us": "Average", "P99_us": "P99", "max_us": "Maximum"}[metric]
    allv = []
    for wl in "ABCDEF":
        for s in SCHEMES:
            for op in ["SCAN" if wl == "E" else "READ"] + ([SECOND[wl]] if wl in SECOND else []):
                allv.append(
                    st.mean(values(Q, metric, scheme=s, phase="run", workload=wl, operation=op)) * scale
                )
    top_tick, step = nice_top(max(allv), 3)
    extent = top_tick * 1.2
    gap = extent * 0.2
    off = np.linspace(-0.3, 0.3, 5)
    f_update_max = max(
        (
            st.mean(values(Q, metric, scheme=s, phase="run", workload="F", operation="UPDATE")) * scale
            for s in SCHEMES
        )
    )
    for wi, wl in enumerate("ABCDEF"):
        op = "SCAN" if wl == "E" else "READ"
        for s, x in zip(SCHEMES, wi + off):
            v = [z * scale for z in values(Q, metric, scheme=s, phase="run", workload=wl, operation=op)]
            assert len(v) == 3
            bar(ax, x, v, s, 0.14, base=gap, numeric=False)
            point(name, s, wl + ":" + op, metric, unit, v)
            if wl in SECOND:
                v = [
                    z * scale
                    for z in values(Q, metric, scheme=s, phase="run", workload=wl, operation=SECOND[wl])
                ]
                assert len(v) == 3
                bar(ax, x, v, s, 0.14, base=-gap, negative=True, numeric=False)
                point(name, s, wl + ":" + SECOND[wl], metric, unit, v)
                extra_update_label = metric in ("max_us", "P99_us") and (wl, s) in {
                    ("A", "dual_20ms"),
                    ("B", "dual_20ms"),
                    ("B", "dual_5ms"),
                }
                extra_update_label = extra_update_label or (
                    metric == "P99_us" and wl == "A" and (s == "dual_5ms")
                )
                if SECOND[wl] == "INSERT" or wl == "F" or extra_update_label:
                    microseconds = st.mean(v) / scale
                    if microseconds >= 1000000:
                        text = f"{microseconds / 1000000:.3g}s"
                    elif microseconds >= 1000:
                        text = f"{microseconds / 1000:.0f}m"
                    else:
                        text = (
                            f"{microseconds:.0f}" if microseconds >= 10 else f"{microseconds:.2g}"
                        ) + "u"
                    offset = 3 + (17.5 if wl == "F" else 15) * (SCHEMES.index(s) % 2)
                    label_value = f_update_max if wl == "F" else st.mean(v)
                    ax.annotate(
                        text,
                        (x, -gap - label_value),
                        xytext=(0, -offset),
                        textcoords="offset points",
                        rotation=90,
                        ha="center",
                        va="top",
                        fontsize=5.8,
                        zorder=5,
                    )
        ax.text(wi, gap * 0.48, op.title(), ha="center", va="center", fontsize=7.0)
        if wl in SECOND:
            ax.text(
                wi,
                -gap * 0.48,
                "UPD." if SECOND[wl] == "UPDATE" else "INS.",
                ha="center",
                va="center",
                fontsize=7.0,
            )
    for y in [gap, -gap]:
        ax.axhline(y, color="black", lw=0.45)
    ax.set(
        xlim=(-0.55, 5.55),
        xticks=range(6),
        xticklabels=list("ABCDEF"),
        ylim=(-extent - gap, extent + gap),
        ylabel=f"{ml} Latency ({unit})",
    )
    val = np.arange(4) * step
    ticks = [-(gap + z) for z in val[::-1]] + [gap + z for z in val]
    ax.set_yticks(ticks, [f"{max(0, abs(t) - gap):g}" for t in ticks])
    ax.tick_params(length=2.4, pad=1.5)
    ax.yaxis.labelpad = 1.0
    ax.yaxis.set_label_coords(0.045, 0.55, transform=fig.transFigure)
    ax.yaxis.label.set_verticalalignment("center")
    export(fig, name)


rc = {
    "font.family": "DejaVu Sans",
    "font.size": 7.5,
    "axes.labelsize": 7.8,
    "xtick.labelsize": 7.2,
    "ytick.labelsize": 7.2,
    "axes.linewidth": 0.45,
    "hatch.linewidth": 0.6,
    "axes.grid": False,
    "pdf.fonttype": 42,
    "ps.fonttype": 42,
    "svg.fonttype": "none",
    "figure.facecolor": "white",
    "savefig.facecolor": "white",
}


def render(number):
    with plt.rc_context(rc):
        if number == 8:
            throughput()
        elif number == 9:
            load()
        elif number == 10:
            fig = plt.figure(figsize=(7.06, 0.16))
            legend(fig, y=0.99, ncol=5, font=7.2)
            export(fig, "task4_run_latency_legend")
            run("max_us", "task4_run_latency_max")
            run("P99_us", "task4_run_latency_p99")
            run("avg_us", "task4_run_latency_avg")

    with (OUTPUT / f"figure{number:02d}-points.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
