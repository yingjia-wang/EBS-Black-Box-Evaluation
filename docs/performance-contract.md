# Performance Contract · Figures 2–5

Run each experiment once per [device](setup.md#reference-systems). The [fio driver](../benchmarks/fio/runner.py)
uses io_uring and Direct I/O, repeating each configuration three times.

Replace the experiment and device in both commands. The first previews the workload.
**Execution overwrites the disk.** Verify [`TEST_DISK`](setup.md#test-volumes) first.

```sh
python3 run.py --experiment latency-access --device AL1
sudo python3 run.py --experiment latency-access --device AL1 \
  --target "${TEST_DISK:?Set the unmounted test disk path}" \
  --execute --allow-device-overwrite
```

## Latency and access patterns

**Figures 2 and 4** · `latency-access` · AM1, AL1, SSD

Each configuration runs for 30s. Figure 2 compares mean and P99 total latency
(`lat_ns`) across devices. Figure 4 compares random and sequential write
throughput at the same request size and queue depth.

## Sustained random writes

**Figure 3** · `garbage-collection` · AM1, AM2, AL1, AL2, SSD

Start with a fresh volume. Four jobs issue 128KB random writes at queue depth
four per job. Together they write three times the volume capacity per repetition,
nine times in total.

For a local SSD smaller than the default 1024 GiB, pass `--ssd-capacity-bytes N`
with the byte capacity rounded down to a multiple of 524288.
[Plotting](../README.md#plotting) uses the first repetition by default.
Select another with `--gc-repetition 2` or `--gc-repetition 3`.

## Read/write mix

**Figure 5** · `read-write-mix` · AM1, AM2, AL1, AL2, SSD

The write fraction ranges from 0% to 100% in steps of 20 percentage points. Each mix runs
for 30s with 256KB requests for bandwidth and 4KB requests for IOPS.

The reconstructed local SSD controls for Figures 4 and 5 use the
[common write grid and single-job mix grid](../benchmarks/configs/fio.py), respectively.
