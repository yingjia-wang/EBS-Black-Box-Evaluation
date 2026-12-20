# Experimental Setup

Follow the [Quick Start](../README.md#quick-start) to build fio 3.38 and RocksDB-E.
Run `python3 scripts/check_environment.py --paper` on each benchmark host.

## Reference systems

| ID | Volume | Host | Region | Bandwidth (GB/s) | IOPS |
| --- | --- | --- | --- | ---: | ---: |
| AM1 | AWS io2, 2048 GiB | m6in.xlarge | Tokyo | 3.1 | 100000 |
| AM2 | AWS gp3, 256 GiB | m6in.xlarge | Tokyo | 0.13 | 5000 |
| AL1 | Alibaba Cloud ESSD PL3, 2048 GiB | ecs.g7.4xlarge | Shanghai | 1.1 | 105000 |
| AL2 | Alibaba Cloud ESSD PL0, 256 GiB | ecs.g7.4xlarge | Shanghai | 0.18 | 5000 |
| SSD | Samsung 970 Pro, 1 TB | 4 × Xeon Platinum 8160 | Local | — | — |

The table lists approximate volume budgets. Provision AM2 with 125 MiB/s and 5000 IOPS.
Check instance credits before short tests and monitor them during sustained writes.

| Host | vCPUs / RAM | fio | RocksDB-E |
| --- | --- | --- | --- |
| AWS | 4 / 16GB | Ubuntu 24.04, `7.0.0-1014-aws` | Ubuntu 22.04, `6.8.0-1066-aws` |
| Alibaba Cloud | 16 / 64GB | Ubuntu 24.04, `6.8.0-139-generic` | Ubuntu 24.04, `6.8.0-147-generic` |
| Local | 1TB RAM | Debian 11, `5.10.0-32-amd64` | — |

## Test volumes

- **fio overwrites the target disk.** Verify the device with `lsblk -o NAME,SIZE,TYPE,MOUNTPOINTS,SERIAL,SCHED`.
  Set `TEST_DISK` to the path of a disposable, unmounted whole disk with no partitions or holders and scheduler `none`.
- **YCSB** uses a mounted volume with Direct I/O support. Set `DATA_ROOT` to the absolute path of an empty, writable directory on that volume.

Keep the build and results on a separate disk.

## Plotting

Install `uv` on the plotting host so [plot.py](../plot.py) can fetch the dependencies for each figure.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install uv
```

Copy one complete directory per suite or segment into `results/raw/`, preserving its contents.
To use another input directory, pass `--runs /path/to/runs` to the [plotting commands](../README.md#plotting).
