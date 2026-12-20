# Rate-Limiting Model · Figures 6 and 7

Run both sweeps on AM1, AM2, AL1 and AL2. Each [configuration](../benchmarks/configs/fio.py)
runs three times for 120s. The bandwidth and IOPS tests use 256KB and 4KB
sequential writes, respectively, at queue depth one per job.

**Execution overwrites the disk.** Verify [`TEST_DISK`](setup.md#test-volumes) before running either sweep.

## Budget sweep

Figure 6 varies the number of workers across five levels for each budget.

```sh
sudo python3 run.py --experiment performance-budget --device AM2 \
  --target "${TEST_DISK:?Set the unmounted test disk path}" \
  --execute --allow-device-overwrite
```

## Refill sweep

Figure 7 varies the pause between write batches to model client-side token refills.
Run `refill-interval` once per device on AM2, AL1 and AL2.

```sh
sudo python3 run.py --experiment refill-interval --device AL2 \
  --target "${TEST_DISK:?Set the unmounted test disk path}" \
  --execute --allow-device-overwrite
```

For AM1, run each of the eight segments on a separate instance with available
burst credits. Replace `--device AL2` above with `--device AM1 --segment BW-block02`
for the first segment, then repeat for the remaining segments.

| Interval (ms) | Bandwidth segment | IOPS segment |
| --- | --- | --- |
| 1000, 500 | `BW-block02` | `IOPS-block02` |
| 100, 50 | `BW-block03` | `IOPS-block03` |
| 20 | `BW-block04` | `IOPS-block04` |
| 10, 5 | `BW-block05` | `IOPS-block05` |
