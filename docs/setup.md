# Setup and resource planning

[Overview](../README.md) · [Troubleshooting](troubleshooting.md)

## Choose a scope

| Scope | Requirements | Expected output |
| --- | --- | --- |
| Inspect plans and run unit tests | Python 3.10+ on Linux or macOS | JSON on stdout and a passing test report |
| Compile and smoke-test | C++17 compiler, build tools and a writable temporary filesystem | Two native binaries, four C++ tests, six smoke checks |
| Run the paper workloads | Dedicated Linux hosts and disposable data volumes | New measurement directories |
| Analyze results | A machine with Python 3.10+, uv and the required completed suites | Tables, PDF panels and previews |

Allow several GB for a build, plus space for local measurements. Start with
four compiler jobs on an 8–16GB host and reduce `JOBS` if memory is limited.
The small tests use local storage only. The full experiment requires separate
AWS and Alibaba Cloud resources and a local SSD. Cloud time, storage, IOPS,
and traffic can incur charges. No script creates, resizes, or terminates
instances or volumes.

## Build

Use Ubuntu 22.04 or 24.04 for the full workflow. Run from the repository root.

```sh
bash scripts/install.sh --system
JOBS=4 bash scripts/build.sh
python3 scripts/check_environment.py --paper
python3 -m unittest discover -s tests -v
python3 tests/smoke_test.py
```

`install.sh --system` uses apt to install a compiler, CMake, Ninja, Python,
curl, util-linux, libaio and development headers for Snappy, LZ4, Zstandard
and zlib. The script verifies the SHA-256 of the fio 3.38 source archive
before building `build/fio/fio`. `build.sh` builds `build/ycsb/ycsb` and runs
CTest. If the dependencies are already present, omit `--system`. To use a
local copy of the exact source archive, set `FIO_ARCHIVE` to its absolute
path before calling the installer.

The default build directory is `build/`. To change it, export an absolute
`BUILD_DIR` before installation, building and testing. The experiment drivers
also accept `--binary`. Set `JOBS=2` on memory-constrained hosts.

On macOS with Xcode command-line tools and Homebrew, install the prerequisites
with `brew install cmake ninja lz4 snappy zstd` and use `bash scripts/install.sh`
without `--system`. Omit `--paper` from the environment check. The macOS fio
smoke test uses synchronous file I/O. Linux uses io_uring. Smoke tests exercise
temporary files and make no claims about device performance.

### Tested build environments

The build and smoke tests passed on Ubuntu 24.04 ARM64 with GCC 13.3
and on macOS ARM64 with Apple Clang 21. The Linux test used a local VM
and temporary files. These tests verify functionality. Reproducing the
paper's device measurements requires separate runs on the reference systems.

## Reference systems

| ID | Service and volume | Host and region | Approx. GB/s | Approx. IOPS |
| --- | --- | --- | ---: | ---: |
| AM1 | AWS io2, 2048 GiB | m6in.xlarge, Tokyo | 3.1 | 100000 |
| AM2 | AWS gp3, 256 GiB | m6in.xlarge, Tokyo | 0.13 | 5000 |
| AL1 | Alibaba Cloud ESSD PL3, 2048 GiB | ecs.g7.4xlarge, Shanghai | 1.1 | 105000 |
| AL2 | Alibaba Cloud ESSD PL0, 256 GiB | ecs.g7.4xlarge, Shanghai | 0.18 | 5000 |
| SSD | Samsung 970 Pro, nominal 1 TB | Local server | Device dependent | Device dependent |

The AWS instance has 4 vCPUs and 16GB RAM. The Alibaba Cloud instance has
16 vCPUs and 64GB RAM. For fio both ran Ubuntu 24.04 LTS, with kernels
`7.0.0-1014-aws` and `6.8.0-139-generic`, respectively. For the case study,
AWS ran Ubuntu 22.04 LTS with `6.8.0-1066-aws` and Alibaba Cloud ran Ubuntu
24.04 LTS with `6.8.0-147-generic`. The local host used four Xeon Platinum
8160 processors, 1TB RAM, Debian 11 and kernel `5.10.0-32-amd64`.

Record the actual region, storage tier, provisioned IOPS and throughput,
instance limits, credit balances, kernel, filesystem, and test times alongside
your runs. The table gives approximate volume budgets. For AM2 configure
5000 IOPS and 125 MiB/s. An instance can cap aggregate volume performance.
Keep unrelated I/O off the test host. Verify available instance credits for
short tests and monitor them through sustained writes. The drivers do not
access provider APIs or verify credit state.

## Storage safety

**fio overwrites existing data.** Confirm the disk identity against the
provider or physical serial number. Never run these jobs on a system disk,
a disk containing a filesystem you want to keep, or shared storage. Inspect
the target before adding any execution flags.

```sh
lsblk -o NAME,SIZE,TYPE,RO,MOUNTPOINTS,MODEL,SERIAL,SCHED
```

The driver requires a Linux block device with no partitions, mounts or
holders, a writable span large enough for the plan, and scheduler `none`.
It checks those conditions but cannot tell whether an unmounted disk holds
valuable data. Use a dedicated fresh volume for GC. Use a separate mounted
filesystem supporting Direct I/O for YCSB and a different volume for results.
Keep directory paths simple and absolute.

## Plotting

Install uv on the analysis host if needed.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install uv
uv --version
```

`plot.py` calls uv with isolated Python 3.11 and 3.14 environments for
[Figures 2–7](../requirements/fio.txt) and [Figures 8–11](../requirements/rocksdb.txt).
Initial setup downloads the interpreters and pinned packages if absent.
The plotting host does not need fio, RocksDB or cloud credentials. Use
`python3 scripts/check_environment.py --plotting` on a combined build and
analysis host. On an analysis-only host, `uv --version` suffices.

## Time and cleanup

The fio grids contain 1623 individual runs. Nominal timed I/O totals about
21.2 hours across all hosts, excluding initialization, startup, GC, and waits
for credit recovery. Estimate one GC run as three times the address span
divided by the sustained write rate. For the case study, time a Load plus
its compaction barrier and Run on your host, then multiply by the number
of cases in each plan. Runtime varies with configuration. The drivers cap
each suite at 24 hours.

Back up the complete measurement directories before releasing resources.
Check for failed suites and retained test databases. Shut down the experiment
hosts and release volumes through your provider after collecting the results.
