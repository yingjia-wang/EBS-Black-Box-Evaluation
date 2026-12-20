import argparse
import json
import os
import shutil
import sys
import time
from pathlib import Path

from benchmarks.common.runner import (
    ARTIFACT,
    RAW,
    file_lock,
    require,
    reset_directory,
    run_process,
    sha,
    start_output,
    write,
)
from benchmarks.common.validation import options_evidence, validate_measurement
from benchmarks.configs.devices import BUDGETS
from benchmarks.configs.ycsb import SCHEMES, SEEDS, WORKLOADS, YCSB_BASE


def properties(
    provider, scheme, workload, repetition, block_size=4096, codec="none", compressibility="high"
):
    p = dict(YCSB_BASE)
    for operation in ("read", "update", "insert", "scan", "readmodifywrite"):
        p[operation + "proportion"] = 0
    p["requestdistribution"] = "zipfian"
    p.update(WORKLOADS[workload])
    bandwidth, iops, delay = BUDGETS[provider]
    p.update(
        seed=SEEDS[repetition],
        operationcount=500000 if workload == "E" else 1000000,
        bytes_per_sec=0 if scheme == "rocksdb" else 10 * 1024**3 if scheme == "calcspar" else bandwidth,
        iops_per_sec=0 if scheme == "rocksdb" else iops,
        refill_period_us={
            "calcspar": 1000000,
            "dual_1s": 1000000,
            "dual_20ms": 20000,
            "dual_5ms": 5000,
            "rocksdb": 20000,
        }[scheme],
        valuebytepattern={"low": "C", "medium": "B", "high": "A"}[compressibility],
    )
    p["rocksdb.block_size"] = block_size
    p["rocksdb.delayed_write_rate"] = 10 * 1024**3 if scheme in ("rocksdb", "calcspar") else delay
    if codec != "none":
        p["rocksdb.compression_per_level"] = ",".join([codec] * 7)
    return p


def make_cases(dataset, provider, block_size=None, workload=None):
    cases = []
    if dataset == "rate_limit":
        points = [(scheme, wl, 4096, "none", "high") for scheme in SCHEMES for wl in WORKLOADS]
    else:
        require(
            block_size in (4096, 65536) and workload in ("A", "C"),
            "Select one block size and A/C workload",
        )
        points = [
            ("dual_20ms", workload, block_size, codec, level)
            for codec in ("none", "lz4", "zstd")
            for level in ("low", "medium", "high")
        ]
    for scheme, wl, size, codec, level in points:
        for rep in (1, 2, 3):
            p = properties(provider, scheme, wl, rep, size, codec, level)
            cases.append(
                dict(
                    id=f"{scheme}-{wl}-b{size}-{codec}-{level}-r{rep:02d}",
                    provider=provider,
                    scheme=scheme,
                    workload=wl,
                    repetition=rep,
                    compression=codec,
                    block_size_bytes=size,
                    expected_delayed_write_rate_Bps=p["rocksdb.delayed_write_rate"],
                    properties=p,
                )
            )
    return cases


def execute(args, cases):
    require(sys.platform.startswith("linux"), "YCSB experiments require Linux")
    require(args.data_root is not None, "--data-root is required for execution")
    require(args.binary is not None, "--binary must point to the instrumented YCSB executable")
    binary = args.binary.resolve(strict=True)
    require(binary.is_file() and os.access(binary, os.X_OK), "Instrumented YCSB executable is missing")
    with binary.open("rb") as stream:
        require(stream.read(4) == b"\x7fELF", "Expected a Linux native YCSB executable")
    data = args.data_root.resolve(strict=True)
    require(data.is_dir(), "--data-root must be an existing directory on the dedicated data volume")
    suite = (
        "ycsb-rate-limit"
        if args.dataset == "rate_limit"
        else f"ycsb-compression-b{args.block_size}-{args.workload}"
    )
    output = (args.output or RAW / f"{suite}-{args.provider}").resolve()
    owned = data / f"uc-{suite}-{args.provider}"
    require(
        not output.is_relative_to(owned) and not owned.is_relative_to(output),
        "Keep result and database directories separate",
    )
    with file_lock(data / ".uc-benchmark.lock"):
        require(
            not owned.exists(),
            f"Database directory already exists: {owned}. Inspect it before rerunning.",
        )
        print(f"Running {suite} on {args.provider}. Results: {output}", flush=True)
        root = start_output(
            output,
            dict(
                dataset=args.dataset,
                provider=args.provider,
                scope=suite,
                cases=cases,
                automatic_retry=False,
            ),
            binary,
        )
        reset_directory(owned, f"database:{suite}:{args.provider}")
        deadline = time.monotonic() + 24 * 3600
        for case in cases:
            remaining = deadline - time.monotonic()
            require(remaining > 0, "24-hour measurement window exhausted")
            out = root / case["id"]
            out.mkdir()
            db = owned / case["id"]
            db.mkdir()
            owner = dict(case=case["id"], output=str(root))
            write(db / "owner.json", owner)
            workload = out / "workload.properties"
            workload.write_text("".join(f"{k}={v}\n" for k, v in sorted(case["properties"].items())))
            measurement = out / "measurement.json"
            run_process(
                [
                    binary,
                    "-load",
                    "-run",
                    "-db",
                    "rocksdb",
                    "-P",
                    workload,
                    "-p",
                    f"rocksdb.dbname={db / 'db'}",
                    "-p",
                    f"measurement.output={measurement}",
                ],
                out,
                min(21600, remaining),
            )
            value = json.loads(measurement.read_text())
            validate_measurement(value, case["properties"])
            metadata = out / "database-metadata"
            metadata.mkdir()
            for path in (db / "db").iterdir():
                if (
                    path.is_file()
                    and not path.is_symlink()
                    and (path.name.startswith("OPTIONS-") or path.name in ("LOG", "CURRENT"))
                ):
                    shutil.copyfile(path, metadata / path.name)
            options_evidence(metadata, case)
            write(out / "complete.json", dict(measurement_sha256=sha(measurement)))
            require(
                db.parent == owned
                and not db.is_symlink()
                and json.loads((db / "owner.json").read_text()) == owner,
                "Owned database identity differs",
            )
            if not args.keep_db:
                shutil.rmtree(db)
        if not args.keep_db:
            shutil.rmtree(owned)
        write(root / "complete.json", dict(cases=len(cases), provider=args.provider))


def main(dataset, argv):
    parser = argparse.ArgumentParser(
        allow_abbrev=False, description="Native RocksDB/YCSB: 64 threads, consecutive n=3"
    )
    parser.add_argument("--provider", choices=list(BUDGETS), default="Alibaba")
    parser.add_argument("--binary", type=Path, help="Path to the instrumented native YCSB executable")
    parser.add_argument("--data-root", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--keep-db", action="store_true")
    parser.add_argument("--execute", action="store_true")
    if dataset == "compression":
        parser.add_argument(
            "--block-size", type=int, choices=(4, 64), required=True, help="SST block size in KB"
        )
        parser.add_argument("--workload", choices=("A", "C"), required=True)
    args = parser.parse_args(argv)
    args.dataset = dataset
    cases = make_cases(
        dataset,
        args.provider,
        args.block_size * 1024 if dataset == "compression" else None,
        args.workload if dataset == "compression" else None,
    )
    if args.execute:
        if args.binary is None:
            args.binary = Path(os.getenv("BUILD_DIR", ARTIFACT / "build")) / "ycsb/ycsb"
        execute(args, cases)
    else:
        print(json.dumps(dict(dataset=dataset, provider=args.provider, cases=cases), indent=2))
