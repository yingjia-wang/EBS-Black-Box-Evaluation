# Use an out-of-source build; never reuse copied Linux objects or CMake caches.
BUILD_DIR ?= ../../build/ycsb-standalone
ROCKSDB_LIBRARY ?= ../../build/rocksdb/librocksdb.a
.PHONY: all clean
all:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release -DROCKSDB_LIBRARY=$(abspath $(ROCKSDB_LIBRARY))
	cmake --build $(BUILD_DIR) --parallel
clean:
	cmake --build $(BUILD_DIR) --target clean
