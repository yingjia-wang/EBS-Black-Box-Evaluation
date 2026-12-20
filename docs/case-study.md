# RocksDB-E Case Study · Figures 8–11

Use AM2 on AWS and AL2 on Alibaba Cloud. Set `PROVIDER=AWS` or `PROVIDER=Alibaba`
on the corresponding host and point `DATA_ROOT` to the [mounted test directory](setup.md#test-volumes).

For each run, 64 threads load 10 million records into a fresh database.
After flushes and compactions finish, the threads issue a total of one million
requests (500000 for workload E). Each [workload](../benchmarks/configs/ycsb.py)
runs three times with different seeds.

## I/O regulation

Figures 8–10 compare throughput and latency across YCSB workloads A–F.

```sh
python3 run.py --experiment rate-limiting --provider "${PROVIDER:?Set AWS or Alibaba}" \
  --data-root "${DATA_ROOT:?Set the mounted database directory}" --execute
```

| Configuration | I/O limits | Refill interval |
| --- | --- | --- |
| R | None | — |
| RC | IOPS | 1s |
| RE | [Bandwidth and IOPS](../benchmarks/configs/devices.py) | 1s, 20ms, 5ms |

For each of the five configurations, we average 18 Load phases across all six
workloads and three Run phases per workload. Maximum latency is the mean of
the per-run maxima.

## Compression

Figure 11 uses RE(20ms) and compares uncompressed data, LZ4 and Zstandard
at three levels of [value compressibility](../rocksdb-e/YCSB/core/random_byte_generator.h).
Run both workloads at each SST block size (4KB and 64KB).

```sh
for block in 4 64; do
  for workload in A C; do
    python3 run.py --experiment compression --provider "${PROVIDER:?Set AWS or Alibaba}" \
      --block-size "$block" --workload "$workload" \
      --data-root "${DATA_ROOT:?Set the mounted database directory}" --execute || exit 1
  done
done
```

The three panels use the Load phase of A and the Run phases of C and A.
`figure11-footprint.csv` reports space savings from live SST sizes after
the read-only workload C.

## Results

[Generate the plots](../README.md#plotting) for each provider. The accompanying
`figureNN-points.csv` files report the run count, mean, sample standard deviation
and coefficient of variation. CPU cost is process CPU time per successful YCSB request.
