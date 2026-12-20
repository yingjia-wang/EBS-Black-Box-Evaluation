#!/usr/bin/env python3
"""Check a build without opening devices or connecting to a provider."""

import argparse
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=Path,
        default=Path(os.getenv("BUILD_DIR", Path(__file__).resolve().parents[1] / "build")),
    )
    parser.add_argument(
        "--paper", action="store_true", help="Require Linux and io_uring for full experiments"
    )
    parser.add_argument("--plotting", action="store_true", help="Require uv")
    args = parser.parse_args()
    failed = []

    def check(name, ok):
        print(f"[{'OK' if ok else 'FAIL'}] {name}")
        if not ok:
            failed.append(name)

    print(platform.system(), platform.machine(), platform.release(), sys.version.split()[0])
    check("Python >= 3.10", sys.version_info >= (3, 10))
    for name in ["cmake", "ninja", "c++"] + (["uv"] if args.plotting else []):
        check(name, shutil.which(name) is not None)
    fio = args.build_dir / "fio/fio"
    ycsb = args.build_dir / "ycsb/ycsb"
    check("RocksDB-E with YCSB", ycsb.is_file() and os.access(ycsb, os.X_OK))
    present = fio.is_file() and os.access(fio, os.X_OK)
    check(
        "fio 3.38",
        present and subprocess.check_output([fio, "--version"], text=True).strip() == "fio-3.38",
    )
    if args.paper:
        check("Linux", sys.platform.startswith("linux"))
        for name in ["lsblk", "blockdev"]:
            check(name, shutil.which(name) is not None)
        check(
            "io_uring engine",
            present and subprocess.run([fio, "--enghelp=io_uring"], capture_output=True).returncode == 0,
        )
        path = Path("/proc/sys/kernel/io_uring_disabled")
        check("io_uring not globally disabled", not path.exists() or path.read_text().strip() != "2")
        print("Check device identity, scheduler, capacity and instance credits separately.")
    if failed:
        sys.exit("See docs/setup.md for prerequisites.")


if __name__ == "__main__":
    main()
