"""RocksDB rate limiting (Figures 8-10)."""

from . import runner


def run(argv):
    runner.main("rate_limit", argv)
