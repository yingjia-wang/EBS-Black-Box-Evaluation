#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build=${BUILD_DIR:-"$root/build"}
cmake -S "$root/rocksdb-e" -B "$build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DBUILD_TESTING=ON -DPORTABLE=1
cmake --build "$build" --parallel "${JOBS:-4}" --target ycsb \
  core_contract_test binding_sizes_test compaction_barrier_test block_size_property_test
ctest --test-dir "$build" --output-on-failure
