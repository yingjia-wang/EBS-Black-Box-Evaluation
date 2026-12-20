//
//  rocksdb_db.h
//  YCSB-cpp
//
//  Copyright (c) 2020 Youngjae Lee <ls4154.lee@gmail.com>.
//

#ifndef YCSB_C_ROCKSDB_DB_H_
#define YCSB_C_ROCKSDB_DB_H_

#include <string>
#include <mutex>

#include "core/db.h"
#include "utils/properties.h"

#include <rocksdb/db.h>
#include <rocksdb/options.h>
#include <rocksdb/rate_limiter.h>
#include <rocksdb/statistics.h>

namespace ycsbc {

class RocksdbDB : public DB {
 public:
  RocksdbDB() = default;
  ~RocksdbDB() override { Cleanup(); }

  void Init() override;

  void Cleanup() override;
  std::string GetMetricsJSON() override;
  CompactionBarrierResult WaitForCompaction(uint64_t timeout_us) override;

  Status Read(const std::string &table, const std::string &key,
              const std::vector<std::string> *fields, std::vector<Field> &result) override {
    return (this->*(method_read_))(table, key, fields, result);
  }

  Status Scan(const std::string &table, const std::string &key, int len,
              const std::vector<std::string> *fields, std::vector<std::vector<Field>> &result) override {
    return (this->*(method_scan_))(table, key, len, fields, result);
  }

  Status Update(const std::string &table, const std::string &key, std::vector<Field> &values) override {
    return (this->*(method_update_))(table, key, values);
  }

  Status Insert(const std::string &table, const std::string &key, std::vector<Field> &values) override {
    return (this->*(method_insert_))(table, key, values);
  }

  Status Delete(const std::string &table, const std::string &key) override {
    return (this->*(method_delete_))(table, key);
  }

  void LogStats() override {
    std::string stats;
    if (db_ && db_->GetProperty("rocksdb.stats", &stats))
      printf("--- RocksDB instance %d stats ---\n%s\n", db_id, stats.c_str());

    // Print detailed statistics from Statistics object
    if (db_) {
      auto db_opt = db_->GetOptions();
      if (db_opt.statistics) {
        printf("--- Block Cache & Read Statistics ---\n");
        printf("BLOCK_CACHE_MISS: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_MISS));
        printf("BLOCK_CACHE_HIT: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_HIT));
        printf("BLOCK_CACHE_ADD: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_ADD));
        printf("BLOCK_CACHE_DATA_MISS: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_DATA_MISS));
        printf("BLOCK_CACHE_DATA_HIT: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_DATA_HIT));
        printf("BLOCK_CACHE_FILTER_MISS: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_FILTER_MISS));
        printf("BLOCK_CACHE_FILTER_HIT: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_FILTER_HIT));
        printf("BLOCK_CACHE_INDEX_MISS: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_INDEX_MISS));
        printf("BLOCK_CACHE_INDEX_HIT: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOCK_CACHE_INDEX_HIT));
        printf("BLOOM_FILTER_USEFUL: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOOM_FILTER_USEFUL));
        printf("BLOOM_FILTER_FULL_POSITIVE: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::BLOOM_FILTER_FULL_POSITIVE));
        printf("MEMTABLE_HIT: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::MEMTABLE_HIT));
        printf("MEMTABLE_MISS: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::MEMTABLE_MISS));
        printf("GET_HIT_L0: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::GET_HIT_L0));
        printf("GET_HIT_L1: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::GET_HIT_L1));
        printf("GET_HIT_L2_AND_UP: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::GET_HIT_L2_AND_UP));
        printf("NUMBER_KEYS_READ: %lld\n", (long long)db_opt.statistics->getTickerCount(rocksdb::NUMBER_KEYS_READ));
        printf("--- End Statistics ---\n");
      }
    }
  }

 private:
  void GetOptions(const utils::Properties &props, rocksdb::Options *opt,
                  std::vector<rocksdb::ColumnFamilyDescriptor> *cf_descs);
  void SerializeRow(const std::vector<Field> &values, std::string &data) const;
  void DeserializeRowFilter(std::vector<Field> &values, const char *p, const char *lim,
                                   const std::vector<std::string> &fields);
  void DeserializeRowFilter(std::vector<Field> &values, const std::string &data,
                                   const std::vector<std::string> &fields);
  void DeserializeRow(std::vector<Field> &values, const char *p, const char *lim);
  void DeserializeRow(std::vector<Field> &values, const std::string &data);

  Status ReadSingle(const std::string &table, const std::string &key,
                    const std::vector<std::string> *fields, std::vector<Field> &result);
  Status ScanSingle(const std::string &table, const std::string &key, int len,
                    const std::vector<std::string> *fields,
                    std::vector<std::vector<Field>> &result);
  Status UpdateSingle(const std::string &table, const std::string &key,
                      std::vector<Field> &values);
  Status MergeSingle(const std::string &table, const std::string &key,
                     std::vector<Field> &values);
  Status InsertSingle(const std::string &table, const std::string &key,
                      std::vector<Field> &values);
  Status DeleteSingle(const std::string &table, const std::string &key);

  Status (RocksdbDB::*method_read_)(const std::string &, const std:: string &,
                                    const std::vector<std::string> *, std::vector<Field> &);
  Status (RocksdbDB::*method_scan_)(const std::string &, const std::string &,
                                    int, const std::vector<std::string> *,
                                    std::vector<std::vector<Field>> &);
  Status (RocksdbDB::*method_update_)(const std::string &, const std::string &,
                                      std::vector<Field> &);
  Status (RocksdbDB::*method_insert_)(const std::string &, const std::string &,
                                      std::vector<Field> &);
  Status (RocksdbDB::*method_delete_)(const std::string &, const std::string &);

  int fieldcount_;
  bool historical_contract_ = false;

  rocksdb::DB *db_ = nullptr;
  rocksdb::WriteOptions write_options_;
  std::string db_path_;

};

DB *NewRocksdbDB();

// Public for native validation against an owned, fresh RocksDB instance.
DB::CompactionBarrierResult RocksDBCompactionBarrier(rocksdb::DB &db, uint64_t timeout_us);

} // ycsbc

#endif // YCSB_C_ROCKSDB_DB_H_

