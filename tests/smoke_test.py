#!/usr/bin/env python3
# ruff: noqa: E402
"""Run a small functional check on private temporary files. No block device required."""

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from benchmarks.common.results import metrics
from benchmarks.common.runner import require
from benchmarks.common.validation import (
    options_evidence,
    parse_result,
    validate_measurement,
)
from benchmarks.rocksdb.runner import properties


def smoke_fio(binary, tmp):
    engine = "io_uring" if sys.platform.startswith("linux") else "sync"
    options = dict(
        ioengine=engine,
        rw="randwrite",
        size="4m",
        bs="4k",
        iodepth=1,
        filename=str(tmp / "scratch.bin"),
        lat_percentiles=1,
        percentile_list=99,
    )
    run = subprocess.run(
        [
            binary,
            "--name=file-only",
            *[f"--{k}={v}" for k, v in options.items()],
            "--output-format=json+,normal",
        ],
        check=True,
        capture_output=True,
        text=True,
        timeout=60,
    )
    raw = parse_result(run.stdout, options)
    point = metrics(raw)
    require(point["write_Bps"] > 0 and point["P99_ms"] is not None, "fio measurement missing")
    print(f"PASS fio ({engine}, temporary 4 MB file, total latency)")


def smoke_ycsb(binary, tmp):
    variants = [
        ("rocksdb", "none", 4096),
        ("calcspar", "none", 4096),
        ("dual_1s", "none", 4096),
        ("dual_20ms", "lz4", 4096),
        ("dual_5ms", "zstd", 65536),
    ]
    for scheme, codec, block in variants:
        out = tmp / scheme
        out.mkdir()
        p = properties("Alibaba", scheme, "A", 1, block, codec, "medium")
        p.update(recordcount=1024, operationcount=512)
        p["rocksdb.cache_size"] = 16777216
        db = out / "db"
        workload = out / "workload.properties"
        workload.write_text("".join(f"{k}={v}\n" for k, v in sorted(p.items())))
        answer = out / "measurement.json"
        cmd = [
            binary,
            "-load",
            "-run",
            "-db",
            "rocksdb",
            "-P",
            workload,
            "-p",
            f"rocksdb.dbname={db}",
            "-p",
            f"measurement.output={answer}",
        ]
        result = subprocess.run(cmd, cwd=out, capture_output=True, text=True, timeout=90)
        require(result.returncode == 0, result.stderr[-1200:] + result.stdout[-500:])
        validate_measurement(json.loads(answer.read_text()), p)
        options_evidence(
            db,
            dict(
                compression=codec,
                block_size_bytes=block,
                expected_delayed_write_rate_Bps=p["rocksdb.delayed_write_rate"],
            ),
        )
        print(f"PASS {scheme}, {codec}, {block // 1024} KB SST blocks")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=Path(os.getenv("BUILD_DIR", ROOT / "build")))
    parser.add_argument("--only", choices=("fio", "rocksdb"))
    args = parser.parse_args()
    build = args.build_dir.resolve()
    with tempfile.TemporaryDirectory(prefix="ebs-smoke-") as folder:
        tmp = Path(folder).resolve()
        if args.only != "rocksdb":
            smoke_fio(build / "fio/fio", tmp)
        if args.only != "fio":
            smoke_ycsb(build / "ycsb/ycsb", tmp)
    print("Functional checks passed. These are not paper measurements.")
