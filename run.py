#!/usr/bin/env python3
"""Preview a full experiment or execute one suite on its dedicated device."""

import argparse
import sys
from importlib import import_module

EXPERIMENTS = {
    "latency-access": "fio.latency_access",
    "garbage-collection": "fio.garbage_collection",
    "read-write-mix": "fio.read_write_mix",
    "performance-budget": "fio.performance_budget",
    "refill-interval": "fio.refill_interval",
    "rate-limiting": "rocksdb.rate_limiting",
    "compression": "rocksdb.compression",
}


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, add_help=False, allow_abbrev=False)
    parser.add_argument("--experiment", choices=EXPERIMENTS, required=True)
    parser.epilog = "Use --experiment NAME --help for options. Without --execute, only print the plan."
    if argv in (["--help"], ["-h"], []):
        parser.print_help()
        return
    args, extra = parser.parse_known_args(argv)
    entry = import_module("benchmarks." + EXPERIMENTS[args.experiment])
    try:
        entry.run(extra)
    except (ValueError, OSError, TimeoutError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main(sys.argv[1:])
