import argparse
import os
from pathlib import Path

os.environ["MPLBACKEND"] = "Agg"
from matplotlib import pyplot as plt

parser = argparse.ArgumentParser()
parser.add_argument("--data", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
parser.add_argument("--provider", choices=("Alibaba", "AWS"), required=True)
parser.add_argument("--gc-window", choices=("common", "full"), default="common")
parser.add_argument("--gc-repetition", type=int, choices=(1, 2, 3), default=1)
args = parser.parse_args()
DATA = args.data
OUTPUT = args.output
OUTPUT.mkdir(parents=True, exist_ok=True)


def save(fig, name, tight=True, **kwargs):
    if tight:
        kwargs.setdefault("bbox_inches", "tight")
    fig.savefig(OUTPUT / f"{name}.pdf", **kwargs)
    preview = dict(kwargs)
    preview.pop("format", None)
    preview["dpi"] = 150
    fig.savefig(OUTPUT / f"{name}.png", **preview)
    plt.close(fig)
