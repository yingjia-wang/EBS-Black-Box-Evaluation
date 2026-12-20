# Rate-limiting model · Figures 6 and 7

[Overview](../README.md) · [Storage safety](setup.md#storage-safety)

Use AM1, AM2, AL1 and AL2. Both sweeps issue direct sequential writes at
queue depth one per job. The bandwidth workload uses 256KB writes and the
IOPS workload uses 4KB writes. The [grids](../benchmarks/configs/fio.py)
specify workers, pause durations and writes per batch. The fio pause models
client pacing. The [RocksDB-E experiments](case-study.md) exercise the actual
token buckets.

## Budget sweep

Preview and then run the suite on each device. The execution command
**overwrites data**. Use only the dedicated unmounted disk verified in Setup.

```sh
python3 run.py --experiment performance-budget --device AM2
sudo python3 run.py --experiment performance-budget --device AM2 \
  --target "${TEST_DISK:?Set the verified disposable disk path}" \
  --execute --allow-device-overwrite
```

The sweep increases the number of workers through five levels for each
resource. Each point runs three times for 120s, totaling 60 minutes per
device before overhead. Compare average and P99 total latency as demand
increases. Look for queuing when either budget becomes binding. Figure 6
orders levels by increasing configured concurrency within each device. The
reference line marks the intended load boundary. Check achieved rates using
`results/processed/fio-runs.csv` before interpreting a new run.

## Refill sweep

Use one invocation per device for AM2, AL1 and AL2. For AM1 preview the
entire plan and run the eight segments separately on dedicated instances
with sufficient credits. Use a fresh results directory per segment. Default
names include the segment.

```sh
python3 run.py --experiment refill-interval --device AM1
python3 run.py --experiment refill-interval --device AL2
sudo python3 run.py --experiment refill-interval --device AM1 --segment BW-block02 \
  --target "${TEST_DISK:?Set the verified disposable disk path}" \
  --execute --allow-device-overwrite
```

For the other devices, change the label and omit the `--segment` argument.

| AM1 bandwidth segment | AM1 IOPS segment | Intervals in ms |
| --- | --- | --- |
| `BW-block02` | `IOPS-block02` | 1000, 500 |
| `BW-block03` | `IOPS-block03` | 100, 50 |
| `BW-block04` | `IOPS-block04` | 20 |
| `BW-block05` | `IOPS-block05` | 10, 5 |

Each configuration has three 120s runs. Across both resources, allow
84 minutes on AM1, 108 on AM2 and 96 each on AL1 and AL2, before overhead.
Some devices include additional intervals. Figure 7 plots the seven intervals
shared by all devices. It uses the same total-latency field as Figure 6.

Shorter intervals release smaller batches more frequently. Check whether
they reduce long stalls at comparable delivered rates. High-end volumes
showed the largest latency changes in the study. A further reduction from
20ms to 5ms can raise latency. This experiment measures the effect of
client-side pacing and cannot identify a provider's internal refill period.

## Analyze

```sh
python3 plot.py --figures 6 7
```

The two `points.csv` files under `results/processed/figure06/` and
`figure07/` contain per-run and mean latency in ms. The `axis` column gives
worker counts for Figure 6 and intervals in ms for Figure 7. Inspect both
bandwidth and IOPS panels for each provider.
