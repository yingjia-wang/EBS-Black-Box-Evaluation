import csv
import hashlib
import json
import math
import statistics as st
from collections import defaultdict
from pathlib import Path

from benchmarks.common.runner import require, reset_directory, sha, write

MODES = {"randwrite": "rw", "write": "w", "randread": "rr", "read": "r"}
SUFFIX = {"AM1": "essd1", "AL1": "essd2", "AM2": "essd3", "AL2": "essd4", "SSD": "ssd"}


def require_inputs(data, figure, provider):
    data = Path(data)
    if figure in (2, 6, 7):
        names = [f"figure{figure:02d}/points.csv"]
    elif figure == 3:
        names = ["figure03/timeseries.csv"]
    elif figure == 4:
        names = [f"figure04/main_{name}.txt" for name in ("essd1", "essd2", "ssd")]
    elif figure == 5:
        names = [
            f"figure05/{metric}_{name}.txt" for metric in ("bw", "iops") for name in SUFFIX.values()
        ]
    elif figure in (8, 9, 10):
        names = ["case-study/main-phases.csv", "case-study/main-operations.csv"]
    else:
        names = [
            f"figure11/{block}KB/{provider}/{name}"
            for block in (4, 64)
            for name in ("INDEX.json", "per-run-phases.csv", "per-operation.csv")
        ]
    missing = [name for name in names if not (Path(data) / name).is_file()]
    require(not missing, f"Figure {figure} needs completed test data: {', '.join(missing)}")

    # Check the complete plotted grid before launching a plotting environment.
    def records(name):
        with (data / name).open(newline="") as stream:
            return list(csv.DictReader(stream))

    if figure in (2, 6, 7):
        rows = records(names[0])
        keys = ("device", "rw", "bs_KiB", "iodepth") if figure == 2 else ("device", "resource", "axis")
        n = {2: 160, 6: 40, 7: 56}[figure]
        require(
            len(rows) == len({tuple(r[k] for k in keys) for r in rows}) == n
            and all(r["n"] == "3" for r in rows),
            f"Figure {figure} needs {n} distinct points across both providers, each with three repetitions",
        )
    elif figure == 3:
        active = {(r["device"], int(r["repetition"])) for r in records(names[0])}
        require(
            active == {(d, i) for d in SUFFIX for i in (1, 2, 3)},
            "Figure 3 needs three traces for each of five devices",
        )
    elif figure in (4, 5):
        for name in names:
            count = 124 if figure == 4 else 6
            require(
                len((data / name).read_text().splitlines()) == count, f"Expected {count} rows in {name}"
            )
    elif figure in (8, 9, 10):
        from benchmarks.configs.ycsb import SCHEMES, WORKLOADS

        needed = {
            (s, w, p, i) for s in SCHEMES for w in WORKLOADS for p in ("load", "run") for i in (1, 2, 3)
        }
        rows = [
            (r["scheme"], r["workload"], r["phase"], int(r["repetition"]))
            for r in records(names[0])
            if r["provider"] == provider
        ]
        require(
            set(rows) == needed and len(rows) == len(needed),
            f"Figure {figure} needs one complete rate-limiting suite for {provider}",
        )
    else:
        for name in names:
            if name.endswith("phases.csv"):
                rows = records(name)
                needed = {
                    (w, c, level, p, i)
                    for w in ("A", "C")
                    for c in ("none", "lz4", "zstd")
                    for level in ("low", "medium", "high")
                    for p in ("load", "run")
                    for i in (1, 2, 3)
                }
                actual = {
                    (r["workload"], r["codec"], r["compressibility"], r["phase"], int(r["repetition"]))
                    for r in rows
                }
                require(
                    actual == needed and len(rows) == len(needed),
                    f"Missing or duplicate compression points in {name}",
                )


def table(path, rows):
    if not rows:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def triples(rows, key):
    grouped = defaultdict(dict)
    for row in rows:
        group = key(row)
        repetition = int(row["repetition"])
        require(
            repetition not in grouped[group],
            f"Duplicate repetition in {group}; select one complete test run",
        )
        grouped[group][repetition] = row
    result = {}
    for group, reps in grouped.items():
        require(sorted(reps) == [1, 2, 3], f"Expected consecutive n=3 for {group}")
        result[group] = [reps[i] for i in (1, 2, 3)]
    return result


def metrics(value):
    jobs = value["jobs"]
    read_bps = sum(
        j.get("read", {}).get("bw_bytes", j.get("read", {}).get("bw", 0) * 1024) for j in jobs
    )
    write_bps = sum(
        j.get("write", {}).get("bw_bytes", j.get("write", {}).get("bw", 0) * 1024) for j in jobs
    )
    read_iops = sum(j.get("read", {}).get("iops", 0) for j in jobs)
    write_iops = sum(j.get("write", {}).get("iops", 0) for j in jobs)
    active = [j[op] for j in jobs for op in ("read", "write") if j.get(op, {}).get("total_ios", 0)]
    require(active, "Native FIO result contains no completed I/O")
    average = (
        sum(op["lat_ns"]["mean"] * op["total_ios"] for op in active)
        / sum(op["total_ios"] for op in active)
        / 1e6
    )
    p99 = active[0]["lat_ns"]["percentile"]["99.000000"] / 1e6 if len(active) == 1 else None
    return dict(
        read_Bps=read_bps,
        write_Bps=write_bps,
        bw_Bps=read_bps + write_bps,
        read_iops=read_iops,
        write_iops=write_iops,
        iops=read_iops + write_iops,
        mean_ms=average,
        P99_ms=p99,
    )


def bandwidth_series(directory, repetition, device, capacity):
    paths = sorted(directory.glob("bw_bw.*.log"))
    require(len(paths) == 4, f"GC requires four native bandwidth streams: {directory}")
    streams = []
    for path in paths:
        values = []
        previous = 0.0
        for number, line in enumerate(path.read_text().splitlines(), 1):
            parts = line.split(",")
            require(len(parts) >= 3, f"Malformed bandwidth row {path}:{number}")
            end, kib_per_second, direction = float(parts[0]) / 1000, float(parts[1]), int(parts[2])
            require(
                end > previous and kib_per_second >= 0 and direction == 1,
                f"Invalid timestamp, bandwidth or direction in {path}:{number}",
            )
            values.append((previous, end, kib_per_second * 1024))
            previous = end
        require(values, f"Empty bandwidth stream: {path}")
        streams.append(values)
    end = max(v[-1][1] for v in streams)
    common_end = min(v[-1][1] for v in streams)
    buckets = [0.0] * math.ceil(end)
    active = [set() for _ in buckets]
    for index, intervals in enumerate(streams):
        for start, stop, bps in intervals:
            for bucket in range(int(start), min(math.ceil(stop), len(buckets))):
                overlap = min(stop, bucket + 1) - max(start, bucket)
                if overlap > 0:
                    buckets[bucket] += bps * overlap
                    active[bucket].add(index)
    rows = []
    cumulative = 0.0
    for i, amount in enumerate(buckets):
        duration = min(i + 1, end) - i
        cumulative += amount
        rows.append(
            dict(
                device=device,
                repetition=repetition,
                seconds=min(i + 1, end),
                bandwidth_Bps=amount / duration,
                cumulative_bytes=cumulative,
                active_streams=len(active[i]),
                common_end_seconds=common_end,
                capacity_bytes=capacity,
            )
        )
    return rows


def collect(runs):
    runs = Path(runs).resolve()
    roots = (
        [runs]
        if (runs / "plan.json").is_file()
        else sorted(
            {p.parent for p in runs.rglob("complete.json") if (p.parent / "plan.json").is_file()}
        )
    )
    fio, phases, operations, gc = [], [], [], []
    completed = 0
    seen = set()
    for root in roots:
        if not (root / "complete.json").is_file():
            continue
        plan = json.loads((root / "plan.json").read_text())
        identity = (
            plan.get("family") or plan.get("dataset"),
            plan.get("device") or plan.get("provider"),
            plan.get("segment") or plan.get("scope"),
        )
        require(
            identity not in seen,
            f"Duplicate suite {identity}. Select exactly one run per configuration.",
        )
        seen.add(identity)
        require(
            json.loads((root / "complete.json").read_text())["cases"] == len(plan["cases"]),
            "Incomplete suite count",
        )
        environment = json.loads((root / "environment.json").read_text())
        for case in plan["cases"]:
            require(
                Path(case["id"]).name == case["id"] and case["id"] not in (".", "..", ""),
                "Invalid case ID",
            )
            directory = root / case["id"]
            require(not directory.is_symlink(), f"Unexpected symbolic link: {directory}")
            require((directory / "measurement.json").is_file(), f"Missing native result: {directory}")
            value = json.loads((directory / "measurement.json").read_text())
            if "family" in plan:
                from benchmarks.common.validation import parse_result

                parse_result(json.dumps(value), case["options"])
                if plan["family"] == "gc":
                    gc.extend(
                        bandwidth_series(
                            directory, case["repetition"], plan["device"], case["options"]["size"]
                        )
                    )
                else:
                    fio.append(
                        dict(
                            family=plan["family"],
                            device=plan["device"],
                            repetition=case["repetition"],
                            options=case["options"],
                            **metrics(value),
                        )
                    )
                continue
            from benchmarks.common.validation import (
                options_evidence,
                validate_measurement,
            )

            receipt = json.loads((directory / "complete.json").read_text())
            require(
                receipt["measurement_sha256"] == sha(directory / "measurement.json"),
                "Native YCSB result changed after validation",
            )
            validate_measurement(value, case["properties"])
            options_evidence(directory / "database-metadata", case)
            p = case["properties"]
            common = dict(
                provider=plan["provider"],
                dataset=plan["dataset"],
                scheme=case["scheme"],
                workload=case["workload"],
                repetition=case["repetition"],
                block_size_bytes=p["rocksdb.block_size"],
                codec=case["compression"],
                compressibility={"A": "high", "B": "medium", "C": "low"}[p["valuebytepattern"]],
                seed=p["seed"],
                client_threads=p["count"],
                period_us=p["refill_period_us"],
                software_file_IOPS=p["iops_per_sec"],
                software_bandwidth_Bps=p["bytes_per_sec"],
                configured_delayed_write_rate_Bps=p["rocksdb.delayed_write_rate"],
                source_sha256=environment.get("source_sha256", ""),
                software_identity=environment.get("source_sha256")
                or "binary:" + environment["binary_sha256"],
            )
            for phase, native in value["phases"].items():
                identity = dict(common, phase=phase, requests=native["successful_operations"])
                phases.append(
                    dict(
                        identity,
                        runtime_sec=native["runtime_sec"],
                        throughput_ops_sec=native["throughput_ops_sec"],
                        live_sst_bytes=native.get("database_after_phase", {}).get(
                            "rocksdb.live-sst-files-size", ""
                        ),
                        observed_sst_bytes=native.get("database_after_phase", {}).get(
                            "observed_sst_file_bytes", ""
                        ),
                        cpu_us_per_successful_top_level_request=native["cpu"][
                            "microseconds_per_successful_operation"
                        ],
                    )
                )
                for name, op in native["operations"].items():
                    operations.append(
                        dict(
                            identity,
                            operation=name,
                            avg_us=op["latency_us"]["avg"],
                            P99_us=op["latency_us"]["p99"],
                            max_us=op["latency_us"]["max"],
                        )
                    )
        completed += 1
    require(
        completed,
        f"No completed benchmark results in {runs}. Run the test scripts first, or provide --runs.",
    )
    return fio, phases, operations, gc


def export(runs, destination):
    fio, phases, operations, gc = collect(runs)
    require(
        not Path(runs).resolve().is_relative_to(Path(destination).resolve()),
        "Keep raw measurements outside processed output",
    )
    destination = reset_directory(Path(destination).resolve(), "derived-plot-data")
    main = [r for r in fio if r["family"] == "main"]
    main_groups = triples(
        main, lambda r: (r["device"], r["options"]["rw"], r["options"]["bs"], r["options"]["iodepth"])
    )
    # Keep per-run measurements for independent CV and ratio checks.
    table(
        destination / "fio-runs.csv",
        [
            {
                **{k: v for k, v in r.items() if k != "options"},
                **{
                    k: r["options"].get(k, "")
                    for k in (
                        "resource",
                        "rw",
                        "bs",
                        "iodepth",
                        "numjobs",
                        "rwmixwrite",
                        "thinktime",
                        "thinktime_blocks",
                    )
                },
            }
            for r in fio
        ],
    )
    points = []
    for (device, rw, size, depth), records in main_groups.items():
        if device not in ("AM1", "AL1") or size not in (4096, 16384, 65536, 262144) or depth > 16:
            continue
        reference = main_groups.get(("SSD", rw, size, depth))
        if reference is None:
            continue
        row = dict(device=device, rw=rw, bs_KiB=size // 1024, iodepth=depth, n=3)
        for short, metric in [("avg", "mean_ms"), ("p99", "P99_ms")]:
            cloud, ssd = st.mean(r[metric] for r in records), st.mean(r[metric] for r in reference)
            require(ssd > 0, "SSD reference latency must be positive")
            row.update(
                {short + "_ESSD_ms": cloud, short + "_SSD_ms": ssd, short + "_ratio": cloud / ssd}
            )
        points.append(row)
    table(destination / "figure02/points.csv", points)
    for device in sorted({k[0] for k in main_groups}):
        lines = []
        for (dev, rw, size, depth), records in main_groups.items():
            if dev == device:
                values = [
                    st.mean(r["bw_Bps"] for r in records) / 1e6,
                    st.mean(r["iops"] for r in records),
                    st.mean(r["mean_ms"] for r in records) * 1e6,
                ]
                lines.append(f"{(MODES[rw], size // 1024, depth)!r} {values!r}")
        path = destination / f"figure04/main_{SUFFIX[device]}.txt"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("\n".join(lines) + "\n")
    mix = triples(
        [r for r in fio if r["family"] == "mix"],
        lambda r: (r["device"], r["options"]["resource"], r["options"]["rwmixwrite"]),
    )
    for device in sorted({k[0] for k in mix}):
        for resource, metric, scale, prefix in [("BW", "Bps", 1e6, "bw"), ("IOPS", "iops", 1, "iops")]:
            lines = []
            for (dev, res, ratio), records in sorted(mix.items()):
                if (dev, res) == (device, resource):
                    read = st.mean(r["read_" + metric] for r in records) / scale
                    written = st.mean(r["write_" + metric] for r in records) / scale
                    lines.append(f"{ratio} {read:.17g} {written:.17g} {read + written:.17g}")
            if lines:
                path = destination / f"figure05/{prefix}_{SUFFIX[device]}.txt"
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("\n".join(lines) + "\n")
    for family, figure in [("budget", 6), ("refill", 7)]:
        grouped = triples(
            [r for r in fio if r["family"] == family],
            lambda r: (
                r["device"],
                r["options"]["resource"],
                r["options"]["numjobs"]
                if family == "budget"
                else int(r["options"]["thinktime"][:-2]) // 1000,
            ),
        )
        points = []
        for (device, resource, axis), records in grouped.items():
            if figure == 7 and axis not in (1000, 500, 100, 50, 20, 10, 5):
                continue
            row = dict(
                figure=figure,
                provider="aws" if device.startswith("AM") else "ali",
                device=device,
                resource=resource,
                axis=axis,
                n=3,
                workers=records[0]["options"]["numjobs"],
            )
            for metric in ("mean_ms", "P99_ms"):
                values = [r[metric] for r in records]
                require(all(v is not None for v in values), "Pure-write total latency is missing")
                row[metric] = st.mean(values)
                row.update({metric + f"_rep{i}": v for i, v in enumerate(values, 1)})
            points.append(row)
        table(destination / f"figure{figure:02d}/points.csv", points)
    table(destination / "figure03/timeseries.csv", gc)
    table(
        destination / "case-study/main-phases.csv", [r for r in phases if r["dataset"] == "rate_limit"]
    )
    table(
        destination / "case-study/main-operations.csv",
        [r for r in operations if r["dataset"] == "rate_limit"],
    )
    for size in (4096, 65536):
        for provider in ("Alibaba", "AWS"):
            directory = destination / f"figure11/{size // 1024}KB/{provider}"
            selected = [
                r
                for r in phases
                if (r["dataset"], r["block_size_bytes"], r["provider"])
                == ("compression", size, provider)
            ]
            if not selected:
                continue
            table(directory / "per-run-phases.csv", selected)
            table(
                directory / "per-operation.csv",
                [
                    r
                    for r in operations
                    if (r["dataset"], r["block_size_bytes"], r["provider"])
                    == ("compression", size, provider)
                ],
            )
            write(
                directory / "INDEX.json",
                dict(
                    files={
                        name: hashlib.sha256((directory / name).read_bytes()).hexdigest()
                        for name in ("per-run-phases.csv", "per-operation.csv")
                    }
                ),
            )
    write(
        destination / "inputs.json",
        dict(
            runs=str(Path(runs).resolve()),
            fio_runs=len(fio),
            ycsb_phases=len(phases),
            gc_samples=len(gc),
        ),
    )
    return destination
