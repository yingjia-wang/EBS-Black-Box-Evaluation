# RocksDB-E case study · Figures 8–11

[Overview](../README.md) · [Implementation](../rocksdb-e/README.md)

Use AM2 for AWS and AL2 for Alibaba Cloud. Prepare a separate, empty,
writable directory on a **mounted** test volume supporting Direct I/O.
Set `DATA_ROOT` to the absolute path of that directory. Keep the build and
results on another filesystem. Run as an unprivileged user. Check the mount
and free space before starting.

```sh
findmnt --target "${DATA_ROOT:?Set the mounted database directory}"
df -h "$DATA_ROOT"
```

Run the commands below on each provider, setting `PROVIDER=Alibaba` or
`PROVIDER=AWS` on the corresponding host. The label selects software
parameters. It does not provision or connect to a cloud.

## Workload and statistics

Each case starts with a new database. A total of 64 threads load 10 million
records with variable-length hashed keys and one 1000-byte field. The driver
waits for flush and compaction work to finish, then issues one million
top-level requests across all threads (500000 for E). It checks the
30-minute compaction timeout, operation counts and failures. Each phase
has its own timer. WAL is disabled. The block cache is 1 GiB. Direct I/O
covers SST reads and flush/compaction writes.

| Workload | Request mix |
| --- | --- |
| A | 50% reads, 50% updates |
| B | 95% reads, 5% updates |
| C | 100% reads |
| D | 95% reads from the latest keys, 5% inserts |
| E | 95% scans, 5% inserts |
| F | 50% reads, 50% read-modify-writes |

The [configuration](../benchmarks/configs/ycsb.py) fixes three seeds. Run
each point three times consecutively. For latency, the analysis computes the
mean of the per-run statistics, including the mean of the maxima. Pooling
all request histograms would give a different statistic. CPU cost is process
user plus system time, including background work, divided by successful
top-level requests. A read-modify-write counts once in this denominator.

## I/O regulation

```sh
PROVIDER=Alibaba
python3 run.py --experiment rate-limiting --provider "$PROVIDER"
python3 run.py --experiment rate-limiting --provider "$PROVIDER" \
  --data-root "${DATA_ROOT:?Set the mounted database directory}" --execute
```

This produces 90 Load/Run pairs per provider (5 schemes × 6 workloads × 3
repetitions). The same native binary implements all five configurations.

| Label | Scheme | Budget and interval |
| --- | --- | --- |
| R | `rocksdb` | No file I/O limiter |
| RC | `calcspar` | IOPS-only comparison with a nonbinding 10 GiB/s bandwidth cap, 1s interval |
| RE(1s) | `dual_1s` | Both budgets, 1000ms |
| RE(20ms) | `dual_20ms` | Both budgets, 20ms |
| RE(5ms) | `dual_5ms` | Both budgets, 5ms |

RC implements the IOPS-only policy used for comparison. It does not package
a separate Calcspar distribution. [Device settings](../benchmarks/configs/devices.py)
define the software limits for RE. AWS uses 131072000 bytes/s and 5000 file
I/O tokens/s. Alibaba Cloud uses 171966464 bytes/s and 4872 tokens/s.
`rocksdb.delayed_write_rate` is a separate write slowdown setting. The
driver checks its value in RocksDB's OPTIONS files.

- **Figure 8** compares throughput. For each scheme, Load aggregates the 18
  preloads across six workloads. Each workload's Run bar averages three runs.
- **Figure 9** compares average, P99 and maximum insert latency for the same
  18 preloads per scheme. Verify how much a reduction in extreme stalls costs
  in P99 latency.
- **Figure 10** identifies which operations benefit under A–F. Compare
  R and RC against RE(1s) to examine budget control, then compare the three
  RE intervals. Examine maximum, P99 and average latency alongside throughput.
  In the paper, 20ms reduced long stalls while preserving much of the
  throughput. The shortest interval did not improve every operation.

## Compression

Run all four combinations below on each provider. To preview one grid,
omit `--execute`. Each combination uses 27 fresh databases. Keep the
same binary across block sizes.

```sh
python3 run.py --experiment compression --provider "$PROVIDER" --block-size 4 --workload A
for block in 4 64; do
  for workload in A C; do
    python3 run.py --experiment compression --provider "$PROVIDER" \
      --block-size "$block" --workload "$workload" \
      --data-root "${DATA_ROOT:?Set the mounted database directory}" --execute || exit 1
  done
done
```

The design fixes RE(20ms) and varies the SST block size, codec (none,
LZ4 or Zstandard) and value compressibility (low, medium or high).
The [value generator](../rocksdb-e/YCSB/core/random_byte_generator.h)
controls repetition within each six-byte group. No external dataset is needed.
The Figure 11 Load panel uses the preload for workload A. The other two
panels use the Run phases of C and A, respectively. Each plotted point
averages three repetitions.

Compare codecs at the same block size and compressibility. Larger blocks
can expose bandwidth pressure and increase bytes per point lookup. Examine
throughput, CPU cost and latency together. For storage footprint, select
the read-only C Run rows after the post-Load compaction barrier. Use the mean
`live_sst_bytes` for each codec and compute `100 × (1 − compressed / uncompressed)`
at matched settings. The table in
`figure11-footprint.csv` reports these savings for each provider. The
measurement covers live SST files and is independent of provisioned capacity.

## Analyze

```sh
python3 plot.py --provider Alibaba --figures 8 9 10 11
python3 plot.py --provider AWS --figures 8 9 10 11
```

Review the per-provider `figureNN-points.csv` files beside the plots.
They report the number of repetitions, mean, sample standard deviation,
and CV. Per-run phase and operation tables are in
`results/processed/case-study/` and `results/processed/figure11/{4,64}KB/{Alibaba,AWS}/`.
The two providers are analyzed separately. Check each against its own
baselines before comparing the changes across providers.
