#!/usr/bin/env python3
"""Validate locally collected runs, export tables and render selected figures."""

import argparse
import os
from pathlib import Path

from benchmarks.common.results import export, require_inputs
from benchmarks.common.runner import ARTIFACT, RAW, file_lock, run_process


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--figures", type=int, nargs="+", choices=range(2, 12), default=list(range(2, 12))
    )
    parser.add_argument(
        "--runs",
        type=Path,
        default=RAW,
        help="Parent of completed suites collected on one or more hosts",
    )
    parser.add_argument(
        "--provider", choices=("AWS", "Alibaba"), default="Alibaba", help="Figures 8-11 only"
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=ARTIFACT / "results",
        help="Parent for processed/, figures/ and logs/",
    )
    parser.add_argument("--gc-window", choices=("common", "full"), default="common")
    parser.add_argument("--gc-repetition", type=int, choices=(1, 2, 3), default=1)
    args = parser.parse_args()
    out = args.output.resolve()
    runs = args.runs.resolve()
    data = out / "processed"
    if not runs.is_dir():
        parser.error(f"No measurements found at {runs}. Execute the benchmarks first.")
    if out.is_relative_to(runs) or any(
        runs.is_relative_to(out / sub) for sub in ("processed", "figures", "logs")
    ):
        parser.error("Keep the raw measurements separate from the generated output.")
    if not __debug__ or os.getenv("PYTHONOPTIMIZE"):
        parser.error("Disable Python optimization to keep figure consistency checks enabled.")
    try:
        with file_lock(out / ".plot.lock"):
            export(runs, data)
            for n in args.figures:
                require_inputs(data, n, args.provider)
            for n in dict.fromkeys(args.figures):
                profile, version, group = (
                    ("fio", "3.11", "fio") if n <= 7 else ("rocksdb", "3.14", args.provider)
                )
                label = f"figure{n:02d}"
                log = out / "logs" / group / label
                log.mkdir(parents=True, exist_ok=True)
                folder = out / "figures" / group
                cmd = [
                    "uv",
                    "run",
                    "--no-config",
                    "--no-project",
                    "--python",
                    version,
                    "--with-requirements",
                    ARTIFACT / "requirements" / f"{profile}.txt",
                    "python",
                    "-B",
                    "-m",
                    f"plotting.{label}",
                    "--data",
                    data,
                    "--output",
                    folder,
                    "--provider",
                    args.provider,
                    "--gc-window",
                    args.gc_window,
                    "--gc-repetition",
                    args.gc_repetition,
                ]
                print(f"Figure {n} -> {folder}", flush=True)
                run_process(
                    cmd,
                    log,
                    3600,
                    cwd=ARTIFACT,
                    env={
                        **os.environ,
                        "MPLBACKEND": "Agg",
                        "MPLCONFIGDIR": str(out / "logs" / "matplotlib"),
                    },
                )
    except (ValueError, OSError, KeyError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
