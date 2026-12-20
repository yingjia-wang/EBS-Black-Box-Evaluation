"""Application-side token refill sweep (Figure 7)."""

from . import runner


def run(argv):
    runner.main("refill", argv)
