## Black-Box Performance Evaluation of Elastic Block Storage: Contract, Rate-Limiting Model, and Software Exploration (TC'27)

This repository contains [RocksDB-E](rocksdb-e/README.md) and scripts to reproduce Figures 2–11 with fio and YCSB.

### Quick Start

Build and test on Ubuntu 22.04 or 24.04 from the repository root.

```sh
bash scripts/install.sh --system
bash scripts/build.sh
python3 tests/smoke_test.py
```

### Experiments

See [Experimental Setup](docs/setup.md) for the instance and volume configurations.
By default, `run.py` previews the workload. **Executing a fio experiment overwrites the target disk.**

| Figures | Experiment guide | `run.py --experiment` |
| --- | --- | --- |
| 2, 4 | [Latency and access patterns](docs/performance-contract.md#latency-and-access-patterns) | `latency-access` |
| 3 | [Garbage collection](docs/performance-contract.md#sustained-random-writes) | `garbage-collection` |
| 5 | [Read/write mix](docs/performance-contract.md#readwrite-mix) | `read-write-mix` |
| 6 | [Performance budgets](docs/rate-limiting.md#budget-sweep) | `performance-budget` |
| 7 | [Token refill intervals](docs/rate-limiting.md#refill-sweep) | `refill-interval` |
| 8–10 | [I/O regulation](docs/case-study.md#io-regulation) | `rate-limiting` |
| 11 | [Compression](docs/case-study.md#compression) | `compression` |

### Plotting

Collect the completed runs under `results/raw/` on a machine with [uv](docs/setup.md#plotting).
Select the figures you want to generate.

```sh
python3 plot.py --figures 2 3 4 5 6 7
python3 plot.py --figures 8 9 10 11 --provider Alibaba
python3 plot.py --figures 8 9 10 11 --provider AWS
```

`plot.py` writes tables to `results/processed/` and plots to `results/figures/`.
