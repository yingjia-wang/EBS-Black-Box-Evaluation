# Performance contract · Figures 2–5

[Overview](../README.md) · [Device definitions and safety](setup.md#storage-safety)

Use fio 3.38, io_uring, Direct I/O and scheduler `none`. Each point has
three consecutive runs. The [ordered grids](../benchmarks/configs/fio.py)
also specify one-time read-footprint initialization where applicable.
Preserve run order. A dry run prints the complete point list.

```sh
python3 run.py --experiment latency-access --device AL1
python3 run.py --experiment garbage-collection --device AL1
python3 run.py --experiment read-write-mix --device AL1
```

For each experiment, run once per listed device. Substitute the correct
device label on its own host. The following example **overwrites the entire
selected test area**. Set `TEST_DISK` only after verifying a disposable,
unmounted raw disk. Prepare the volume for each experiment independently.

```sh
sudo python3 run.py --experiment latency-access --device AL1 \
  --target "${TEST_DISK:?Set the verified disposable disk path}" \
  --execute --allow-device-overwrite
```

Use the same flags with `garbage-collection` and `read-write-mix` on their
respective test volumes. Each command writes to a separate directory under
`results/raw/` unless `--output` specifies a new suite directory.

## Latency and access patterns

**Figures 2 and 4 · AM1, AL1, SSD.** Run `latency-access` once per device.
Each device has 124 configurations, each repeated three times for 30s per
run. Allow 186 minutes per device plus initialization and process overhead.

- Figure 2 compares average and P99 **total** latency at 4, 16, 64 and 256KB
  and queue depths 1, 2, 4, 8 and 16. Both metrics use fio `lat_ns`. The
  ratio is the mean of the cloud measurements divided by the corresponding
  local mean. The heatmap scale saturates at 30×. Cell text retains the
  measured ratio. Look for the largest relative costs at small I/O sizes and
  low queue depths. The comparison includes the deployment's entire I/O path.
- Figure 4 compares random and sequential writes over seven sizes from 4 to
  256KB and queue depths up to 32. Bars show random-write throughput. Each
  line compares the random and sequential means at matched settings. Inspect
  whether small writes with sufficient concurrency benefit on the high-end
  cloud volumes. The right axis uses finer spacing above 1×.

The local SSD runtime settings for Figures 4 and 5 were only partially
preserved. The drivers use the common write grid for Figure 4 and the
single-job mix grid for Figure 5. Treat these local results as new controls.

## Sustained random writes

**Figure 3 · AM1, AM2, AL1, AL2, SSD.** Use `garbage-collection` on a fresh
volume. Four jobs issue 128KB random writes at queue depth four per job,
each covering the same logical address span. Each writes three quarters of
the span, for a total of three times capacity per repetition. A complete
suite writes nine times the span. The jobs run back to back on the selected
device. Log any differences in initial state.

For SSD the reference span defaults to 1024 GiB. A drive sold as 1 TB can
have fewer bytes. If necessary, pass `--ssd-capacity-bytes N` in both preview
and execution, where N is its actual byte capacity rounded down to a multiple
of 524288. Record the span you used. The driver rejects a span larger than
the device.

The analysis combines the four bandwidth logs in one-second buckets.
The default plot shows repetition 1 until the first stream ends.
Use `--gc-repetition 2` or `3` to inspect the other runs and
`--gc-window full` to include the final partial-stream interval. Compare
progressive throughput degradation with a step down to a stable rate. Check
credit telemetry before attributing a drop to garbage collection.

## Read/write mix

**Figure 5 · AM1, AM2, AL1, AL2, SSD.** Run `read-write-mix` at write
fractions from 0% through 100% in 20-point increments. The bandwidth test
uses 256KB requests and the IOPS test uses 4KB. Each device has 36 runs
of 30s, or 18 minutes before initialization and overhead. Compare aggregate
throughput and IOPS against the write component at a fixed request size.
Inspect whether the totals remain stable across mixes.

## Analyze

After collecting the suites, select the figures for which you have all inputs.

```sh
python3 plot.py --figures 2 4
python3 plot.py --figures 3
python3 plot.py --figures 5
```

The output includes `results/processed/fio-runs.csv` for time-based jobs
and `results/processed/figure03/timeseries.csv` for GC. Rates in the raw
table use bytes/s and IOPS. Plot labels use decimal GB/s and binary request
sizes. To check run-to-run variation, group by device and identical workload
parameters. Divide the sample standard deviation by the arithmetic mean.
Exclude all-zero components when summarizing coefficients of variation.
