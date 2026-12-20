# RocksDB-E

The [YCSB binding](YCSB/rocksdb/rocksdb_db.cc) configures RocksDB for the
[I/O regulation and compression experiments](../docs/case-study.md).

## I/O path

The [file reader](RocksDB/file/random_access_file_reader.cc) and
[writer](RocksDB/file/writable_file_writer.cc) call
[DualRateLimiter](RocksDB/util/dual_rate_limiter.cc), which acquires bandwidth
tokens in chunks and then one IOPS token. The [rate limiter](RocksDB/util/rate_limiter.cc)
handles refills, blocking waits and request priorities.

## Workloads and measurements

[YCSB](YCSB/core/ycsbc.cc) loads the database, waits for flushes and compactions,
then runs the [workload](YCSB/core/core_workload.cc). The client records
[operation latencies](YCSB/core/measurements.cc) and [CPU time](YCSB/core/process_cpu.h).
The [experiment driver](../benchmarks/common/validation.py) validates each run.
