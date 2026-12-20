// FUNCTIONAL_ONLY: tiny native DBs, actual OPTIONS parsing, no performance claim.
#include "rocksdb/rocksdb_db.h"
#include <rocksdb/table.h>
#include <rocksdb/utilities/options_util.h>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void Check(bool ok, const std::string &why) {
  if (!ok) throw std::runtime_error(why);
}
ycsbc::utils::Properties Props(const std::filesystem::path &path) {
  ycsbc::utils::Properties p;
  p.SetProperty("rocksdb.dbname", path.string());
  p.SetProperty("rocksdb.destroy", "true");
  p.SetProperty("artifact.workload_contract", "historical_figure_v1");
  p.SetProperty("fieldcount", "1");
  p.SetProperty("fieldlength", "1000");
  p.SetProperty("rocksdb.use_direct_reads", "false");
  p.SetProperty("rocksdb.use_direct_io_for_flush_and_compaction", "false");
  p.SetProperty("rocksdb.cache_size", "1073741824");
  p.SetProperty("rocksdb.disable_wal", "true");
  p.SetProperty("rocksdb.sync", "false");
  p.SetProperty("bytes_per_sec", "169869312");
  p.SetProperty("iops_per_sec", "4500");
  p.SetProperty("refill_period_us", "20000");
  p.SetProperty("single_burst_bytes", "128000");
  return p;
}
void CheckNoWAL(const std::filesystem::path &path) {
  for (const auto &entry : std::filesystem::directory_iterator(path)) {
    // RocksDB's own diagnostic files are LOG/LOG.old.*, WALs are digits.log.
    const auto name = entry.path().filename().string();
    if (entry.path().extension() == ".log" &&
        !name.empty() && name[0] >= '0' && name[0] <= '9')
      Check(entry.file_size() == 0, "functional binding unexpectedly wrote WAL bytes");
  }
}
}  // namespace
int main(int argc, char **argv) {
  try {
    Check(argc == 2, "expected unique functional output directory");
    const auto root = std::filesystem::absolute(argv[1]);
    Check(!std::filesystem::exists(root), "functional output must be new");
    std::filesystem::create_directories(root);
    int checks = 0;
    for (const std::string value : {"", "16384", "65536"}) {
      for (const std::string codec : {"no", "lz4", "zstd"}) {
        const auto label = value.empty() ? "default" : value;
        const auto path = root / (label + "-" + codec);
        auto p = Props(path);
        p.SetProperty("rocksdb.compression", codec);
        if (!value.empty()) p.SetProperty("rocksdb.block_size", value);
        std::unique_ptr<ycsbc::DB> db(ycsbc::NewRocksdbDB());
        db->SetProps(&p); db->Init();
        std::vector<ycsbc::DB::Field> fields = {{"field0", std::string(1000, 'a')}};
        for (int n = 0; n < 64; ++n)
          Check(db->Insert("usertable", "functional-key-" + std::to_string(n), fields) ==
                    ycsbc::DB::kOK, "functional Put failed");
        const auto barrier = db->WaitForCompaction(5000000);
        Check(barrier.completed, "functional compaction barrier failed");
        std::vector<ycsbc::DB::Field> read;
        Check(db->Read("usertable", "functional-key-0", nullptr, read) ==
                  ycsbc::DB::kOK && read.size() == 1 && read[0].value == fields[0].value,
              "functional Get changed value");
        fields[0].value.assign(1000, 'b');
        Check(db->Update("usertable", "functional-key-0", fields) == ycsbc::DB::kOK,
              "functional historical UPDATE failed");
        db->Cleanup();
        CheckNoWAL(path);
        rocksdb::ConfigOptions config;
        rocksdb::DBOptions db_options;
        std::vector<rocksdb::ColumnFamilyDescriptor> descriptors;
        const auto loaded = rocksdb::LoadLatestOptions(
            config, path.string(), &db_options, &descriptors);
        Check(loaded.ok() && descriptors.size() == 1,
              "cannot parse actual on-disk OPTIONS: " + loaded.ToString());
        const auto *table = descriptors[0].options.table_factory
                                ->GetOptions<rocksdb::BlockBasedTableOptions>();
        const auto expected = value.empty() ? uint64_t{4096} : std::stoull(value);
        Check(table != nullptr && table->block_size == expected,
              "rocksdb.block_size did not reach actual OPTIONS");
        const auto expected_codec = codec == "no" ? rocksdb::kNoCompression :
            (codec == "lz4" ? rocksdb::kLZ4Compression : rocksdb::kZSTD);
        Check(descriptors[0].options.compression == expected_codec,
              "block-size property changed codec");
        std::cout << "FUNCTIONAL_ONLY OPTIONS block_size=" << table->block_size
                  << " codec=" << codec << " WAL=empty_or_absent historical_Get_Update=ok\n";
        ++checks;
      }
    }
    int invalid_id = 0;
    for (const std::string bad : {"", "0", "-1", "+16384", " 16384", "16384 ",
                                  "16KiB", "16384junk", "16.0", "4294967296",
                                  "18446744073709551616"}) {
      const auto path = root / ("invalid-" + std::to_string(invalid_id++));
      auto p = Props(path); p.SetProperty("rocksdb.block_size", bad);
      std::unique_ptr<ycsbc::DB> db(ycsbc::NewRocksdbDB()); db->SetProps(&p);
      bool rejected = false;
      try { db->Init(); } catch (const std::exception &error) {
        rejected = std::string(error.what()).find("rocksdb.block_size") != std::string::npos;
      }
      Check(rejected && !std::filesystem::exists(path),
            "invalid block-size property was not rejected before database creation");
      ++checks;
    }
    std::cout << "FUNCTIONAL_ONLY block-size checks=" << checks << " passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "functional block-size failure: " << error.what() << '\n';
    return 1;
  }
}
