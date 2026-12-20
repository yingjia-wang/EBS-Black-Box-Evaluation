# RocksDB-E implementation guide

Build from the repository root with `bash scripts/build.sh`. CMake links the
modified RocksDB and the instrumented YCSB client in one build. The executable
is `build/ycsb/ycsb`. The [case study](../docs/case-study.md) configures all
five variants through the same binding.

## Trace an I/O request

1. The [binding](YCSB/rocksdb/rocksdb_db.cc) configures the limiter, Direct I/O,
   cache, codec and SST block size. It marks foreground reads with user priority.
2. The [file reader](RocksDB/file/random_access_file_reader.cc) and
   [writer](RocksDB/file/writable_file_writer.cc) invoke the limiter along the file I/O path.
   These calls account for file I/O. A YCSB request may trigger multiple such
   calls, or none on a cache hit.
3. [DualRateLimiter](RocksDB/util/dual_rate_limiter.cc) acquires bandwidth
   tokens in chunks and then requests one I/O token. A request may hold
   bandwidth tokens while waiting for IOPS tokens.
4. The [underlying limiter](RocksDB/util/rate_limiter.cc) handles refills,
   blocking waits and priority queues. The paper configuration selects
   `historical_figure_v1`, with user requests served first. The API is in
   [rate_limiter.h](RocksDB/include/rocksdb/rate_limiter.h).

## Trace a measurement

[core_workload.cc](YCSB/core/core_workload.cc) generates keys and operations.
[random_byte_generator.h](YCSB/core/random_byte_generator.h) controls value
compressibility. [ycsbc.cc](YCSB/core/ycsbc.cc) distributes the global request
count, runs Load, waits for outstanding flushes and compactions, then measures
the workload. [measurements.cc](YCSB/core/measurements.cc) and
[process_cpu.h](YCSB/core/process_cpu.h) provide operation histograms and
process CPU measurements. The [validation code](../benchmarks/common/validation.py)
checks the effective configuration, phase counts, quiescence and histograms.

The [native tests](YCSB/tests) cover workload semantics, encoded row sizes,
the phase barrier and SST block-size configuration. To rerun them separately,
use `ctest --test-dir build --output-on-failure`.
