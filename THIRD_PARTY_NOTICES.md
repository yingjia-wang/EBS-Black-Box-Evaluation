# Licensing and third-party notices

The root [MIT license](LICENSE) covers the authors' original experiment
drivers, analysis scripts, tests and documentation. The following source
trees retain their own licenses and attribution notices, including the
modifications distributed with them.

- [RocksDB](rocksdb-e/RocksDB) is based on version 9.4.0 with changes to
  rate limiting and file I/O. See [Apache 2.0](rocksdb-e/RocksDB/LICENSE.Apache),
  [GPL v2](rocksdb-e/RocksDB/COPYING), and the [LevelDB notice](rocksdb-e/RocksDB/LICENSE.leveldb).
  The bundled Google Test sources preserve their license headers. The
  [PowerPC assembly header](rocksdb-e/RocksDB/third-party/gcc/ppc-asm.h) retains its GCC
  copyright and license notice, including the GCC Runtime Library Exception.
- [YCSB](rocksdb-e/YCSB) is a modified C++ implementation with a RocksDB
  binding, workload generators and phase measurements. See its
  [Apache 2.0 license](rocksdb-e/YCSB/LICENSE).
- [HdrHistogram_c](rocksdb-e/YCSB/HdrHistogram_c) includes its original
  [CC0 dedication](rocksdb-e/YCSB/HdrHistogram_c/COPYING.txt) and
  [BSD 2-Clause option](rocksdb-e/YCSB/HdrHistogram_c/LICENSE.txt).

The setup scripts fetch fio 3.38 at build time. The repository does not bundle
a fio binary. External compilers, compression libraries, Python interpreters
and plotting dependencies retain their respective licenses.
