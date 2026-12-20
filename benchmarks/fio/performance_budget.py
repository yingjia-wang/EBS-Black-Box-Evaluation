"""Bandwidth and IOPS pressure (Figure 6)."""

from . import runner


def run(argv):
    runner.main("budget", argv)
