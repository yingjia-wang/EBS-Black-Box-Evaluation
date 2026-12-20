# Troubleshooting

[Overview](../README.md) · [Setup](setup.md)

| Symptom | What to check |
| --- | --- |
| CMake cannot find a codec | Install the Snappy, LZ4, Zstandard and zlib development packages. Start with a fresh `BUILD_DIR` after changing compilers. |
| Compiler is killed | Lower `JOBS` to 1 or 2. Check RAM and disk space. |
| fio version or archive mismatch | Use the installer and the specified fio 3.38 source tag. Check network access and the archive hash. A program called `fio` on PATH may belong to another package. |
| io_uring fails on Linux | Check the kernel, container policy and `/proc/sys/kernel/io_uring_disabled`. Run the file-only check on a compatible host. |
| Direct I/O error in YCSB | Use a filesystem that supports Direct I/O. For smoke tests set `TMPDIR` to an existing private directory there. |
| Disk rejected | Recheck the target identity, mounts, partitions, holders, read-only flag, scheduler, and capacity. Never bypass the checks. |
| No measurement files | The default command only prints a plan. Measurements appear after explicit execution. Plotting requires completed suites. |
| Duplicate or missing points | Supply one complete suite per configuration to `--runs`. Collect all eight AM1 segments for Figure 7 and all four compression combinations per provider for Figure 11. |
| Reused output path | Move the old suite outside the input collection or choose a new `--output`. New runs never replace an existing suite. |
| Unexpected plot or validation error | Inspect `results/logs/` and the failing case's command and stderr. Avoid `python -O`. Use a new output directory if changing the input collection. |

The original C++ sources may emit compiler warnings. In the tested builds,
Apple Clang reported a deprecated LZ4 API and a memory-copy warning in
RocksDB. GCC reported indentation in YCSB's JSON writer. Older CMake
versions can also report an unused policy setting. Check the build exit
code and test results before using the binaries.

## Interrupted measurements

Each suite records `plan.json` and `environment.json`. Each case has its
own command, stdout and stderr. The suite receives `complete.json` only
after all cases pass validation. No automatic retry takes place. A partial
suite is excluded from discovery. Check the failing case and preserve it
separately before rerunning a complete suite.

YCSB normally deletes the private test database after validating the
measurement and copying the relevant metadata. `--keep-db` retains every
database and may consume much more space than the test volume provides.
An interrupted suite can leave its private directory behind. Confirm that
no benchmark is running, then move that directory aside before restarting.

## Share only the code

Keep measurement trees, application logs, generated plots and credentials
outside releases. Command and environment records may identify local paths,
devices or hosts. The root ignore rules cover the default output and build
directories. Review any custom output paths separately.
