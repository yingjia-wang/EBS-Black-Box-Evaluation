# Black-Box Performance Evaluation of Elastic Block Storage

**Contract, Rate-Limiting Model, and Software Exploration**  
Yingjia Wang and Ming-Chang Yang · IEEE Transactions on Computers

This artifact lets you measure cloud block storage with fio, build RocksDB-E,
and evaluate its I/O limiter and compression policies with YCSB. The seven
experiments generate the inputs for Figures 2–11. Figure 1 illustrates the
architecture.

The repository contains source code, workload definitions, tests, and
instructions. All measurements and figures are generated locally. The authors'
measurements, databases, and precomputed plots are excluded.

## Quick start

Run from the repository root. To inspect an experiment on a machine with
Python 3.10 or later, start with a plan. This command needs no cloud account,
build, or storage device.

```sh
python3 run.py --experiment refill-interval --device AM1 --segment BW-block04
python3 -m unittest discover -s tests -v
```

For a functional check on Ubuntu, run the following commands. The first
installs system dependencies using sudo and builds a private copy of fio.
If the packages are already installed, omit `--system`.

```sh
bash scripts/install.sh --system
bash scripts/build.sh
python3 scripts/check_environment.py --paper
python3 tests/smoke_test.py
```

Expect four passing C++ tests and a `Functional checks passed` message.
The smoke test uses temporary files and small synthetic workloads. It
exercises fio and the five RocksDB configurations without accessing a raw
block device. See [Setup](docs/setup.md) for build options and plotting.

## Reproduce the experiments

**Raw-device fio runs destroy data.** Use a separate disposable, unmounted
disk. The default action prints the plan. Running fio requires `--execute`,
`--target`, and `--allow-device-overwrite`. RocksDB uses an existing directory on
a mounted test volume. You provision and release all resources yourself.

| Paper | Experiment passed to `run.py --experiment` | Evaluation guide |
| --- | --- | --- |
| III-B, III-D · Figures 2, 4 | `latency-access` | [Latency and access patterns](docs/performance-contract.md#latency-and-access-patterns) |
| III-C · Figure 3 | `garbage-collection` | [Sustained random writes](docs/performance-contract.md#sustained-random-writes) |
| III-E · Figure 5 | `read-write-mix` | [Read/write mix](docs/performance-contract.md#readwrite-mix) |
| IV-A · Figure 6 | `performance-budget` | [Budget sweep](docs/rate-limiting.md#budget-sweep) |
| IV-A · Figure 7 | `refill-interval` | [Refill sweep](docs/rate-limiting.md#refill-sweep) |
| V-C · Figures 8–10 | `rate-limiting` | [I/O regulation](docs/case-study.md#io-regulation) |
| V-F · Figure 11 | `compression` | [Compression](docs/case-study.md#compression) |

The guides specify hardware, commands, repetitions, output files, and
comparisons. The [implementation guide](rocksdb-e/README.md) maps the design
to the relevant C++ code. Software budgets and workload grids live in
[benchmarks/configs](benchmarks/configs).

## Analyze new measurements

Copy each **complete suite directory** into `results/raw/` on one plotting
host, retaining its name and contents. Subdirectories for different machines
are allowed. Select a single run of each suite and keep partial or alternative
runs elsewhere. Install `uv` as described in [Setup](docs/setup.md#plotting).
After collecting all required measurements, run

```sh
python3 plot.py --figures 2 3 4 5 6 7
python3 plot.py --figures 8 9 10 11 --provider Alibaba
python3 plot.py --figures 8 9 10 11 --provider AWS
```

You can request a subset, e.g. `python3 plot.py --figures 8 --provider AWS`.
Each invocation validates the collected runs and regenerates derived tables
under `results/processed/`. Look in `results/figures/{fio,Alibaba,AWS}/` for
plots and `results/logs/` for plotting logs. To read a separate collection use
`--runs /path/to/raw`. Set `--output /path/to/analysis` for a new analysis
directory. Keep the raw collection outside generated subdirectories.

Cloud performance depends on placement, instance limits, credit state, and
service changes. Compare trends under matched conditions. The local SSD
controls for Figures 4 and 5 use reconstructed grids. See the
[performance contract guide](docs/performance-contract.md) for details.

## Citation and licenses

See [CITATION.cff](CITATION.cff), [LICENSE](LICENSE), and
[third-party notices](THIRD_PARTY_NOTICES.md). For common failures, see
[Troubleshooting](docs/troubleshooting.md).
