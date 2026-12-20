import argparse
import json
import os
import stat
import subprocess
import sys
import time
from pathlib import Path

from benchmarks.common.runner import (
    ARTIFACT,
    RAW,
    require,
    run_process,
    start_output,
    target_lock,
    write,
)
from benchmarks.common.validation import parse_result
from benchmarks.configs.devices import CAPACITY_GIB
from benchmarks.configs.fio import BUDGET, INITIALIZATION, MAIN, MIX, REFILL

GIB = 1024**3
FIXED = dict(
    ioengine="io_uring",
    direct=1,
    offset=0,
    group_reporting=1,
    randrepeat=0,
    zero_buffers=0,
    refill_buffers=0,
    scramble_buffers=1,
    buffer_compress_percentage=0,
    lat_percentiles=1,
    clat_percentiles=1,
    slat_percentiles=1,
    percentile_list="50:90:95:99:99.9:99.99",
    log_avg_msec=1000,
)


def configurations(family, device, segment=None):
    rows = []
    if family == "main":
        for rw, bs, depth in MAIN[device]:
            rows.append(
                dict(
                    resource="MAIN",
                    rw=rw,
                    bs=bs,
                    iodepth=depth,
                    numjobs=1,
                    size=100 * GIB,
                    runtime=30,
                    time_based=1,
                    thread=0,
                )
            )
    elif family == "gc":
        capacity = CAPACITY_GIB[device] * GIB
        rows.append(
            dict(
                resource="GC",
                ioengine="io_uring",
                direct=1,
                rw="randwrite",
                bs=131072,
                iodepth=4,
                numjobs=4,
                size=capacity,
                io_size=capacity * 3 // 4,
                group_reporting=1,
                log_avg_msec=1000,
            )
        )
    elif family == "mix":
        for resource, bs, depth, jobs, ratio in MIX[device]:
            rows.append(
                dict(
                    resource=resource,
                    rw="randrw",
                    bs=bs,
                    iodepth=depth,
                    numjobs=jobs,
                    rwmixwrite=ratio,
                    size=256 * GIB,
                    runtime=30,
                    time_based=1,
                    thread=0,
                )
            )
    else:
        points = BUDGET[device] if family == "budget" else REFILL[device][segment]
        for resource, bs, jobs, period, blocks in points:
            rows.append(
                dict(
                    resource=resource,
                    rw="write",
                    bs=bs,
                    iodepth=1,
                    numjobs=jobs,
                    size=256 * GIB,
                    runtime=120,
                    time_based=1,
                    thread=1,
                    thinktime=f"{period}us",
                    thinktime_blocks=blocks,
                    thinktime_blocks_type="issue",
                )
            )
    return rows


def make_cases(family, device, segment=None):
    return [
        dict(
            id=f"p{point:03d}-r{rep:02d}",
            repetition=rep,
            options=({**FIXED, **row} if family != "gc" else row),
        )
        for point, row in enumerate(configurations(family, device, segment), 1)
        for rep in (1, 2, 3)
    ]


def job_text(case, target, output):
    for path in (target, output):
        require(
            Path(path).is_absolute() and not any(c in str(path) for c in "\n\r\0:;[]#\\"),
            "FIO paths must be absolute and contain no job-file delimiters",
        )
    options = {k: v for k, v in case["options"].items() if k != "resource"}
    options.update(filename=str(target), write_bw_log=str(output / "bw"))
    if case["options"].get("time_based") == 1:
        options["write_iops_log"] = str(output / "iops")
    return "[global]\n" + "\n".join(f"{k}={v}" for k, v in options.items()) + f"\n\n[{case['id']}]\n"


def check_target(target, minimum_bytes):
    require(sys.platform.startswith("linux"), "FIO experiments require Linux")
    target = target.resolve(strict=True)
    require(stat.S_ISBLK(target.stat().st_mode), "Use an unmounted dedicated block device")
    mounted = subprocess.check_output(["lsblk", "-nr", "-o", "MOUNTPOINTS", str(target)], text=True)
    require(not mounted.strip(), "The target or one of its partitions is mounted")
    types = subprocess.check_output(["lsblk", "-nr", "-o", "TYPE", str(target)], text=True).split()
    require(types == ["disk"], "Use an unpartitioned disk without child devices")
    info = target.stat()
    sysdev = Path(f"/sys/dev/block/{os.major(info.st_rdev)}:{os.minor(info.st_rdev)}")
    require(not any((sysdev / "holders").iterdir()), "Target is in use by another block device")
    require((sysdev / "ro").read_text().strip() == "0", "Target is read-only")
    capacity = int(subprocess.check_output(["blockdev", "--getsize64", str(target)], text=True))
    require(capacity >= minimum_bytes, "Target is smaller than the experiment address range")
    info = target.stat()
    scheduler = Path(f"/sys/dev/block/{os.major(info.st_rdev)}:{os.minor(info.st_rdev)}/queue/scheduler")
    require(
        "[none]" in scheduler.read_text(), "Set the dedicated device scheduler to none before execution"
    )
    return target


def execute(family, device, segment, target, output, binary, cases):
    require(binary.is_file() and os.access(binary, os.X_OK), "FIO executable is missing")
    version = subprocess.check_output([str(binary), "--version"], text=True, timeout=10).strip()
    require(version == "fio-3.38", "Use the frozen fio-3.38 version")
    target = check_target(target, max(c["options"]["size"] for c in cases))
    plan = dict(
        family=family,
        device=device,
        segment=segment,
        cases=cases,
        repetitions=3,
        external_device_preparation=True,
        automatic_retry=False,
    )
    with target_lock(target):
        root = start_output(output, plan, binary)
        deadline = time.monotonic() + 24 * 3600
        if (family, device) in INITIALIZATION:
            size, rate, seed = INITIALIZATION[family, device]
            out = root / "initialization"
            out.mkdir()
            argv = [
                str(binary),
                "--name=read-footprint-init",
                f"--filename={target}",
                "--rw=write",
                "--bs=262144",
                "--ioengine=io_uring",
                "--direct=1",
                "--iodepth=4",
                "--numjobs=1",
                f"--size={size}",
                f"--rate={rate}",
                "--time_based=0",
                "--group_reporting=1",
                "--randrepeat=0",
                f"--randseed={seed}",
                "--zero_buffers=0",
                "--refill_buffers=0",
                "--scramble_buffers=1",
                "--buffer_compress_percentage=0",
                "--output-format=json+,normal",
            ]
            run_process(
                argv, out, min(max(600, int(size / rate * 2) + 120), deadline - time.monotonic())
            )
            value = parse_result((out / "stdout.log").read_text(), {})
            require(
                sum(j["write"]["io_bytes"] for j in value["jobs"]) == size,
                "Read-footprint initialization incomplete",
            )
        for case in cases:
            remaining = deadline - time.monotonic()
            require(remaining > 0, "24-hour measurement window exhausted")
            out = root / case["id"]
            out.mkdir()
            (out / "job.fio").write_text(job_text(case, target, out))
            run_process(
                [binary, "--output-format=json+,normal", out / "job.fio"],
                out,
                min(case["options"].get("runtime", 24 * 3600) + 120, remaining),
            )
            value = parse_result(
                (out / "stdout.log").read_text(), {**case["options"], "filename": str(target)}
            )
            write(out / "measurement.json", value)
        write(root / "complete.json", dict(cases=len(cases), device=device, segment=segment))


def main(family, argv):
    supported = (
        MAIN
        if family == "main"
        else MIX
        if family == "mix"
        else BUDGET
        if family == "budget"
        else REFILL
        if family == "refill"
        else ("AM1", "AM2", "AL1", "AL2", "SSD")
    )
    parser = argparse.ArgumentParser(
        allow_abbrev=False, description=f"FIO {family}: three consecutive repetitions per point"
    )
    parser.add_argument("--device", choices=list(supported), required=True)
    parser.add_argument("--segment", help="Original VM segment; required for AM1 refill execution")
    if family == "gc":
        parser.add_argument(
            "--ssd-capacity-bytes", type=int, help="Local SSD only. Set the actual GC span in bytes."
        )
    parser.add_argument("--target", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--binary", type=Path, help="Path to fio-3.38")
    parser.add_argument("--execute", action="store_true")
    parser.add_argument(
        "--allow-device-overwrite",
        action="store_true",
        help="Acknowledge that the selected dedicated device will lose data",
    )
    args = parser.parse_args(argv)
    segments = REFILL[args.device] if family == "refill" else {"all": None}
    require(args.segment is None or args.segment in segments, "Unknown segment")
    selected = [args.segment] if args.segment else list(segments)
    plans = [
        dict(segment=segment, cases=make_cases(family, args.device, segment)) for segment in selected
    ]
    if family == "gc" and args.ssd_capacity_bytes is not None:
        size = args.ssd_capacity_bytes
        require(
            args.device == "SSD" and size >= GIB and size % (4 * 131072) == 0,
            "Use --ssd-capacity-bytes only for SSD with at least 1 GiB and a multiple of 524288 bytes",
        )
        for case in plans[0]["cases"]:
            case["options"].update(size=size, io_size=3 * size // 4)
    if not args.execute:
        print(
            json.dumps(
                dict(
                    family=family,
                    device=args.device,
                    plans=plans,
                    SSD_scope="Current SSD control grid for Figures 2/4/5"
                    if args.device == "SSD"
                    else None,
                ),
                indent=2,
            )
        )
        return
    require(
        args.allow_device_overwrite,
        "fio overwrites a raw device. Check the device and pass --allow-device-overwrite.",
    )
    require(args.target is not None, "--target is required for execution")
    require(len(selected) == 1, "Execute one original AM1 refill segment on each dedicated VM")
    segment = selected[0]
    output = (args.output or RAW / f"fio-{family}-{args.device}-{segment}").resolve()
    if args.binary is None:
        args.binary = Path(os.getenv("BUILD_DIR", ARTIFACT / "build")) / "fio/fio"
    executable = args.binary.resolve(strict=True)
    print(f"Writing {args.device} on {args.target}. Results: {output}", flush=True)
    execute(family, args.device, segment, args.target, output, executable, plans[0]["cases"])
