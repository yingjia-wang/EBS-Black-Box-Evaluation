//
//  rocksdb_db.cc
//  YCSB-cpp
//
//  Copyright (c) 2020 Youngjae Lee <ls4154.lee@gmail.com>.
//  Modifications Copyright 2023 Chengye YU <yuchengye2013 AT outlook.com>.
//

#include "rocksdb_db.h"

#include "core/core_workload.h"
#include "core/artifact_contract.h"
#include "core/process_cpu.h"
#include "core/db_factory.h"
#include "utils/utils.h"

#include <rocksdb/cache.h>
#include <rocksdb/filter_policy.h>
#include <rocksdb/merge_operator.h>
#include <rocksdb/status.h>
#include <rocksdb/utilities/options_util.h>
#include <rocksdb/write_batch.h>
#include <rocksdb/rate_limiter.h>
#include <rocksdb/statistics.h>

#include <vector>
#include <iostream>
#include <sstream>
#include <filesystem>
#include <cstring>
#include <chrono>
#include <map>
#include <iomanip>
#include <algorithm>
#include <limits>
#include "utils/json.h"

namespace {
  const std::string PROP_NAME_LOCAL = "rocksdb.dbnamelocal";
  const std::string PROP_NAME_LOCAL_DEFAULT = "/mnt_local/";

  const std::string PROP_NAME_CLOUD = "rocksdb.dbnamecloud";
  const std::string PROP_NAME_CLOUD_DEFAULT = "/mnt_cloud/";

  const std::string PROP_FORMAT = "rocksdb.format";
  const std::string PROP_FORMAT_DEFAULT = "single";

  const std::string PROP_MERGEUPDATE = "rocksdb.mergeupdate";
  const std::string PROP_MERGEUPDATE_DEFAULT = "false";

  const std::string PROP_DESTROY = "rocksdb.destroy";
  const std::string PROP_DESTROY_DEFAULT = "true";

  const std::string PROP_COMPRESSION = "rocksdb.compression";
  const std::string PROP_COMPRESSION_DEFAULT = "no"; // no

  const std::string PROP_COMPRESSION_THREADS = "rocksdb.compression_parallel_threads";
  const std::string PROP_COMPRESSION_THREADS_DEFAULT = "1";

  const std::string PROP_MAX_BG_JOBS = "rocksdb.max_background_jobs";
  const std::string PROP_MAX_BG_JOBS_DEFAULT = "4";

  const std::string PROP_MAX_SUBCOMPACTIONS = "rocksdb.subcompactions";
  const std::string PROP_MAX_SUBCOMPACTIONS_DEFAULT = "0";

  const std::string PROP_TARGET_FILE_SIZE_BASE = "rocksdb.target_file_size_base";
  const std::string PROP_TARGET_FILE_SIZE_BASE_DEFAULT = "0";

  const std::string PROP_TARGET_FILE_SIZE_MULT = "rocksdb.target_file_size_multiplier";
  const std::string PROP_TARGET_FILE_SIZE_MULT_DEFAULT = "0";

  const std::string PROP_MAX_BYTES_FOR_LEVEL_BASE = "rocksdb.max_bytes_for_level_base";
  const std::string PROP_MAX_BYTES_FOR_LEVEL_BASE_DEFAULT = "0";

  const std::string PROP_WRITE_BUFFER_SIZE = "rocksdb.write_buffer_size";
  const std::string PROP_WRITE_BUFFER_SIZE_DEFAULT = "0";

  const std::string PROP_MAX_WRITE_BUFFER = "rocksdb.max_write_buffer_number";
  const std::string PROP_MAX_WRITE_BUFFER_DEFAULT = "0";

  const std::string PROP_COMPACTION_PRI = "rocksdb.compaction_pri";
  const std::string PROP_COMPACTION_PRI_DEFAULT = "-1";

  const std::string PROP_MAX_OPEN_FILES = "rocksdb.max_open_files";
  const std::string PROP_MAX_OPEN_FILES_DEFAULT = "-1";

  const std::string PROP_L0_COMPACTION_TRIGGER = "rocksdb.level0_file_num_compaction_trigger";
  const std::string PROP_L0_COMPACTION_TRIGGER_DEFAULT = "0";

  const std::string PROP_L0_SLOWDOWN_TRIGGER = "rocksdb.level0_slowdown_writes_trigger";
  const std::string PROP_L0_SLOWDOWN_TRIGGER_DEFAULT = "0";

  const std::string PROP_L0_STOP_TRIGGER = "rocksdb.level0_stop_writes_trigger";
  const std::string PROP_L0_STOP_TRIGGER_DEFAULT = "0";

  const std::string PROP_USE_DIRECT_WRITE = "rocksdb.use_direct_io_for_flush_and_compaction";
  const std::string PROP_USE_DIRECT_WRITE_DEFAULT = "true";

  const std::string PROP_USE_DIRECT_READ = "rocksdb.use_direct_reads";
  const std::string PROP_USE_DIRECT_READ_DEFAULT = "true";

  const std::string PROP_USE_MMAP_WRITE = "rocksdb.allow_mmap_writes";
  const std::string PROP_USE_MMAP_WRITE_DEFAULT = "false";

  const std::string PROP_USE_MMAP_READ = "rocksdb.allow_mmap_reads";
  const std::string PROP_USE_MMAP_READ_DEFAULT = "false";

  const std::string PROP_CACHE_SIZE = "rocksdb.cache_size";
  const std::string PROP_CACHE_SIZE_DEFAULT = "1073741824"; //"2147483648"; //"838860800";

  const std::string PROP_BLOCK_SIZE = "rocksdb.block_size";
  const std::string PROP_BLOCK_SIZE_DEFAULT = "4096";

  const std::string PROP_COMPRESSED_CACHE_SIZE = "rocksdb.compressed_cache_size";
  const std::string PROP_COMPRESSED_CACHE_SIZE_DEFAULT = "0";

  const std::string PROP_BLOOM_BITS = "rocksdb.bloom_bits";
  const std::string PROP_BLOOM_BITS_DEFAULT = "10";

  const std::string PROP_CACHE_INDEX_AND_FILTER = "rocksdb.cache_index_and_filter_blocks";
  const std::string PROP_CACHE_INDEX_AND_FILTER_DEFAULT = "false";

  const std::string PROP_PIN_L0_INDEX_AND_FILTER = "rocksdb.pin_l0_filter_and_index_blocks";
  const std::string PROP_PIN_L0_INDEX_AND_FILTER_DEFAULT = "false";

  const std::string PROP_COMPRESSION_PER_LEVEL = "rocksdb.compression_per_level";
  const std::string PROP_COMPRESSION_PER_LEVEL_DEFAULT = "";

  const std::string PROP_INCREASE_PARALLELISM = "rocksdb.increase_parallelism";
  const std::string PROP_INCREASE_PARALLELISM_DEFAULT = "false";

  const std::string PROP_OPTIMIZE_LEVELCOMP = "rocksdb.optimize_level_style_compaction";
  const std::string PROP_OPTIMIZE_LEVELCOMP_DEFAULT = "false";

  const std::string PROP_OPTIONS_FILE = "rocksdb.optionsfile";
  const std::string PROP_OPTIONS_FILE_DEFAULT = "";

  const std::string PROP_ENV_URI = "rocksdb.env_uri";
  const std::string PROP_ENV_URI_DEFAULT = "";

  const std::string PROP_FS_URI = "rocksdb.fs_uri";
  const std::string PROP_FS_URI_DEFAULT = "";

  static std::shared_ptr<rocksdb::Env> env_guard;
  static std::shared_ptr<rocksdb::Cache> block_cache;
#if ROCKSDB_MAJOR < 8
  static std::shared_ptr<rocksdb::Cache> block_cache_compressed;
#endif
} // anonymous

namespace ycsbc {

void RocksdbDB::Init() {
  if (db_) throw utils::Exception("RocksDB initialized twice");
  const auto &props = *props_;
  historical_contract_ = HistoricalFigureContract(props);
  if (props.GetProperty("single_db", "1") != "1")
    throw utils::Exception("artifact supports one shared RocksDB only");
  for (const char *legacy : {"rocksdb.dbnamecloud", "rocksdb.dbnamelocal", "localcount",
                           "rocksdb.optionsfile", "rocksdb.env_uri", "rocksdb.fs_uri"})
    if (props.ContainsKey(legacy)) throw utils::Exception(std::string("unsupported legacy parameter: ") + legacy);
  if (props.GetProperty(PROP_FORMAT, PROP_FORMAT_DEFAULT) != "single" ||
      utils::StrToBool(props.GetProperty(PROP_MERGEUPDATE, "false")))
    throw utils::Exception("artifact supports single-row, non-merge storage only");
  db_path_ = props.GetProperty("rocksdb.dbname");
  if (db_path_.empty() || !std::filesystem::path(db_path_).is_absolute() ||
      std::filesystem::path(db_path_).lexically_normal() == "/")
    throw utils::Exception("rocksdb.dbname must be an absolute non-root directory");
  fieldcount_ = std::stoi(props.GetProperty(CoreWorkload::FIELD_COUNT_PROPERTY, CoreWorkload::FIELD_COUNT_DEFAULT));
  if (fieldcount_ != 1) throw utils::Exception("artifact supports one field0 only");
  if (historical_contract_ && props.GetProperty("fieldlength", "1000") != "1000")
    throw utils::Exception("historical binding requires1000-byte fieldlength");
  method_read_ = &RocksdbDB::ReadSingle;
  method_scan_ = &RocksdbDB::ScanSingle;
  method_update_ = &RocksdbDB::UpdateSingle;
  method_insert_ = &RocksdbDB::InsertSingle;
  method_delete_ = &RocksdbDB::DeleteSingle;
  rocksdb::Options opt;
  opt.create_if_missing = true;
  std::vector<rocksdb::ColumnFamilyDescriptor> ignored;
  GetOptions(props, &opt, &ignored);
  opt.statistics = rocksdb::CreateDBStatistics();
  write_options_.disableWAL = utils::StrToBool(props.GetProperty("rocksdb.disable_wal", "true"));
  write_options_.sync = utils::StrToBool(props.GetProperty("rocksdb.sync", "false"));
  if (write_options_.disableWAL && write_options_.sync)
    throw utils::Exception("rocksdb.sync=true cannot be combined with rocksdb.disable_wal=true");
  const int64_t bytes = std::stoll(props.GetProperty("bytes_per_sec", "0"));
  const int64_t iops = std::stoll(props.GetProperty("iops_per_sec", "0"));
  const int64_t refill = std::stoll(props.GetProperty("refill_period_us", "20000"));
  const int64_t burst = std::stoll(props.GetProperty("single_burst_bytes", "131072"));
  if (bytes < 0 || iops < 0 || refill <= 0 || burst <= 0 || (!historical_contract_ && burst % 4096 != 0))
    throw utils::Exception("invalid rate-limiter budget/refill/alignment");
  if (iops && !bytes) throw utils::Exception("IOPS-only mode requires an explicit high bytes_per_sec budget");
  if (iops > 0) opt.rate_limiter.reset(rocksdb::NewDualRateLimiter(
      bytes, iops, refill, 10, rocksdb::RateLimiter::Mode::kAllIo, false, burst, historical_contract_));
  else if (bytes > 0) opt.rate_limiter.reset(rocksdb::NewGenericRateLimiter(
      bytes, refill, 10, rocksdb::RateLimiter::Mode::kAllIo, false, burst));
  const std::string delayed_rate_text = props.GetProperty(
      "rocksdb.delayed_write_rate", opt.rate_limiter ? "0" : "10737418240");
  if (delayed_rate_text.empty() ||
      delayed_rate_text.find_first_not_of("0123456789") != std::string::npos)
    throw utils::Exception("invalid rocksdb.delayed_write_rate");
  const uint64_t delayed_rate = std::stoull(delayed_rate_text);
  if (delayed_rate > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
    throw utils::Exception("rocksdb.delayed_write_rate exceeds int64 range");
  opt.delayed_write_rate = delayed_rate;
  std::cout << "rate_limiter: bytes_per_sec=" << bytes << " file_io_tokens_per_sec=" << iops
            << " refill_period_us=" << refill << " single_burst_bytes=" << burst
            << " disable_wal=" << write_options_.disableWAL << " sync=" << write_options_.sync
            << " priority_policy=" << (historical_contract_ ? "historical_user_first" : "hierarchical_weighted")
            << std::endl;
  if (utils::StrToBool(props.GetProperty(PROP_DESTROY, "false"))) {
    const auto status = rocksdb::DestroyDB(db_path_, opt);
    if (!status.ok()) throw utils::Exception("RocksDB DestroyDB: " + status.ToString());
  }
  std::filesystem::create_directories(std::filesystem::path(db_path_).parent_path());
  const auto status = rocksdb::DB::Open(opt, db_path_, &db_);
  if (!status.ok()) throw utils::Exception("RocksDB Open: " + status.ToString());
}
void RocksdbDB::Cleanup() {
  delete db_;
  db_ = nullptr;
}

DB::CompactionBarrierResult RocksDBCompactionBarrier(rocksdb::DB &db, uint64_t timeout_us) {
  using Clock = std::chrono::steady_clock;
  const auto started = Clock::now();
  const auto bounded_us = std::min<uint64_t>(timeout_us, 86400ULL * 1000000);
  const auto deadline = started + std::chrono::microseconds(bounded_us);
  struct rusage cpu_begin{}, cpu_end{};
  const bool cpu_begin_ok = getrusage(RUSAGE_SELF, &cpu_begin) == 0;
  std::map<std::string, uint64_t> before, after;
  std::string flush_status = "not_started", wait_status = "not_started", error;
  uint64_t flush_attempts = 0;
  const char *quiescent[] = {
    "rocksdb.num-entries-active-mem-table", "rocksdb.num-entries-imm-mem-tables",
    "rocksdb.num-immutable-mem-table", "rocksdb.mem-table-flush-pending",
    "rocksdb.num-running-flushes", "rocksdb.compaction-pending",
    "rocksdb.num-running-compactions", "rocksdb.background-errors"};
  auto snapshot = [&](std::map<std::string, uint64_t> &values) {
    for (const char *name : quiescent) {
      uint64_t value = 0;
      if (!db.GetIntProperty(name, &value))
        throw utils::Exception(std::string("required RocksDB property unavailable: ") + name);
      values[name] = value;
    }
    uint64_t estimate = 0;
    if (!db.GetIntProperty("rocksdb.estimate-pending-compaction-bytes", &estimate))
      throw utils::Exception("required RocksDB property unavailable: rocksdb.estimate-pending-compaction-bytes");
    values["rocksdb.estimate-pending-compaction-bytes"] = estimate;
  };
  auto wait = [&] {
    const auto remaining = std::chrono::duration_cast<std::chrono::microseconds>(deadline - Clock::now());
    if (remaining.count() <= 0) return rocksdb::Status::TimedOut("compaction barrier deadline");
    rocksdb::WaitForCompactOptions options;
    // flush=true starts this RocksDB version's deadline only after a blocking
    // flush. Schedule an asynchronous flush explicitly instead.
    options.flush = false;
    options.abort_on_pause = true;
    options.wait_for_purge = true;
    options.timeout = remaining;
    return db.WaitForCompact(options);
  };
  bool completed = false;
  try {
    if (!cpu_begin_ok) throw utils::Exception("cannot sample process CPU before compaction barrier");
    if (!timeout_us || timeout_us > 86400ULL * 1000000)
      throw utils::Exception("compaction barrier timeout must be in (0,86400] seconds");
    snapshot(before);
    rocksdb::FlushOptions flush;
    flush.wait = false;
    flush.allow_write_stall = true;
    for (;;) {
      if (Clock::now() >= deadline) throw utils::Exception("compaction barrier deadline before Flush");
      ++flush_attempts;
      const auto status = db.Flush(flush);
      flush_status = status.ToString();
      if (status.ok()) break;
      if (!status.IsTryAgain()) throw utils::Exception("Flush: " + flush_status);
      if (flush_attempts >= 2)
        throw utils::Exception("Flush still rejected after draining background jobs: " + flush_status);
      // A stopped write controller can reject asynchronous Flush. Drain its
      // already queued jobs, then retry scheduling within the SAME deadline.
      const auto drained = wait();
      wait_status = drained.ToString();
      if (!drained.ok()) throw utils::Exception("pre-flush WaitForCompact: " + wait_status);
    }
    const auto status = wait();
    wait_status = status.ToString();
    if (!status.ok()) throw utils::Exception("WaitForCompact: " + wait_status);
    snapshot(after);
    for (const char *name : quiescent)
      if (after.at(name) != 0) throw utils::Exception(std::string("non-quiescent RocksDB property: ") + name);
    if (Clock::now() >= deadline) throw utils::Exception("compaction barrier exceeded its deadline");
    completed = true;
  } catch (const std::exception &exception) {
    error = exception.what();
    if (after.empty()) {
      try { snapshot(after); }
      catch (const std::exception &e) { error += std::string("; final snapshot: ") + e.what(); }
    }
  }
  const double elapsed = std::chrono::duration<double>(Clock::now() - started).count();
  const bool cpu_end_ok = getrusage(RUSAGE_SELF, &cpu_end) == 0;
  if (!cpu_end_ok) { completed = false; error += "; cannot sample process CPU after compaction barrier"; }
  std::ostringstream out;
  out << std::setprecision(12) << "{\"policy\":\"wait_for_compaction_v1\",\"status\":"
      << utils::JsonString(completed ? "complete" : "error")
      << ",\"completed\":" << (completed ? "true" : "false")
      << ",\"timeout_sec\":" << static_cast<double>(timeout_us) / 1000000.0
      << ",\"elapsed_wall_sec\":" << elapsed
      << ",\"flush_status\":" << utils::JsonString(flush_status)
      << ",\"wait_status\":" << utils::JsonString(wait_status)
      << ",\"flush_attempts\":" << flush_attempts
      << ",\"cpu\":" << (cpu_begin_ok && cpu_end_ok ? ProcessCPUJSON(cpu_begin, cpu_end, elapsed) : "null");
  auto emit_snapshot = [&](const char *name, const std::map<std::string, uint64_t> &values) {
    out << ',' << utils::JsonString(name) << ":{";
    bool first = true;
    for (const auto &entry : values) {
      if (!first) out << ',';
      first = false;
      out << utils::JsonString(entry.first) << ':' << entry.second;
    }
    out << '}';
  };
  emit_snapshot("before", before); emit_snapshot("after", after);
  out << ",\"error\":" << utils::JsonString(error) << '}';
  return {completed, out.str()};
}

DB::CompactionBarrierResult RocksdbDB::WaitForCompaction(uint64_t timeout_us) {
  if (!db_) throw utils::Exception("compaction barrier requires an open RocksDB");
  return RocksDBCompactionBarrier(*db_, timeout_us);
}

std::string RocksdbDB::GetMetricsJSON() {
  std::ostringstream out;
  out << "{\"path\":" << utils::JsonString(db_path_);
  for (const char *name : {"rocksdb.live-sst-files-size", "rocksdb.total-sst-files-size",
       "rocksdb.estimate-pending-compaction-bytes", "rocksdb.block-cache-usage",
       "rocksdb.cur-size-all-mem-tables", "rocksdb.estimate-num-keys"}) {
    uint64_t value = 0;
    if (db_->GetIntProperty(name, &value)) out << ',' << utils::JsonString(name) << ':' << value;
  }
  const auto stats = db_->GetOptions().statistics;
  if (stats) {
    const std::pair<const char *, rocksdb::Tickers> counters[] = {
      {"block_cache_data_hits", rocksdb::BLOCK_CACHE_DATA_HIT},
      {"block_cache_data_misses", rocksdb::BLOCK_CACHE_DATA_MISS},
      {"block_cache_hits", rocksdb::BLOCK_CACHE_HIT},
      {"block_cache_misses", rocksdb::BLOCK_CACHE_MISS},
      {"bytes_read", rocksdb::BYTES_READ}, {"bytes_written", rocksdb::BYTES_WRITTEN},
      {"number_keys_read", rocksdb::NUMBER_KEYS_READ}, {"number_keys_written", rocksdb::NUMBER_KEYS_WRITTEN}};
    for (const auto &counter : counters)
      out << ',' << utils::JsonString(counter.first) << ':' << stats->getTickerCount(counter.second);
  }
  uint64_t file_bytes = 0, sst_bytes = 0;
  for (const auto &entry : std::filesystem::directory_iterator(db_path_)) {
    std::error_code ec;
    if (entry.is_regular_file(ec)) {
      const auto n = entry.file_size(ec);
      if (!ec) { file_bytes += n; if (entry.path().extension() == ".sst") sst_bytes += n; }
    }
  }
  out << ",\"observed_directory_file_bytes\":" << file_bytes << ",\"observed_sst_file_bytes\":" << sst_bytes << '}';
  return out.str();
}

void RocksdbDB::GetOptions(const utils::Properties &props, rocksdb::Options *opt,
                           std::vector<rocksdb::ColumnFamilyDescriptor> *cf_descs) {
  std::string env_uri = props.GetProperty(PROP_ENV_URI, PROP_ENV_URI_DEFAULT);
  std::string fs_uri = props.GetProperty(PROP_FS_URI, PROP_FS_URI_DEFAULT);
  rocksdb::Env* env =  rocksdb::Env::Default();;
  if (!env_uri.empty() || !fs_uri.empty()) {
    rocksdb::Status s = rocksdb::Env::CreateFromUri(rocksdb::ConfigOptions(),
                                                    env_uri, fs_uri, &env, &env_guard);
    if (!s.ok()) {
      throw utils::Exception(std::string("RocksDB CreateFromUri: ") + s.ToString());
    }
    opt->env = env;
  }

  const std::string options_file = props.GetProperty(PROP_OPTIONS_FILE, PROP_OPTIONS_FILE_DEFAULT);
  if (options_file != "") {
    rocksdb::ConfigOptions config_options;
    config_options.ignore_unknown_options = false;
    config_options.input_strings_escaped = true;
    config_options.env = env;
    rocksdb::Status s = rocksdb::LoadOptionsFromFile(config_options, options_file, opt, cf_descs);
    if (!s.ok()) {
      throw utils::Exception(std::string("RocksDB LoadOptionsFromFile: ") + s.ToString());
    }
  } else {
    const std::string compression_type = props.GetProperty(PROP_COMPRESSION,
                                                           PROP_COMPRESSION_DEFAULT);
    if (compression_type == "no") {
      opt->compression = rocksdb::kNoCompression;
    } else if (compression_type == "snappy") {
      opt->compression = rocksdb::kSnappyCompression;
    } else if (compression_type == "zlib") {
      opt->compression = rocksdb::kZlibCompression;
    } else if (compression_type == "bzip2") {
      opt->compression = rocksdb::kBZip2Compression;
    } else if (compression_type == "lz4") {
      opt->compression = rocksdb::kLZ4Compression;
    } else if (compression_type == "lz4hc") {
      opt->compression = rocksdb::kLZ4HCCompression;
    } else if (compression_type == "xpress") {
      opt->compression = rocksdb::kXpressCompression;
    } else if (compression_type == "zstd") {
      opt->compression = rocksdb::kZSTD;
    } else {
      throw utils::Exception("Unknown compression type");
    }

    int64_t val = std::stoll(props.GetProperty(PROP_COMPRESSION_THREADS, PROP_COMPRESSION_THREADS_DEFAULT));
    if (val != 0) {
      opt->compression_opts.parallel_threads = val;
    }
    val = std::stoll(props.GetProperty(PROP_MAX_BG_JOBS, PROP_MAX_BG_JOBS_DEFAULT));
    if (val != 0) {
      opt->max_background_jobs = val;
    }
    val = std::stoll(props.GetProperty(PROP_MAX_SUBCOMPACTIONS, PROP_MAX_SUBCOMPACTIONS_DEFAULT));
    if (val > 0) {
      opt->max_subcompactions = static_cast<uint32_t>(val);
    }
    val = std::stoll(props.GetProperty(PROP_TARGET_FILE_SIZE_BASE, PROP_TARGET_FILE_SIZE_BASE_DEFAULT));
    if (val != 0) {
      opt->target_file_size_base = val;
    }
    val = std::stoll(props.GetProperty(PROP_TARGET_FILE_SIZE_MULT, PROP_TARGET_FILE_SIZE_MULT_DEFAULT));
    if (val != 0) {
      opt->target_file_size_multiplier = val;
    }
    val = std::stoll(props.GetProperty(PROP_MAX_BYTES_FOR_LEVEL_BASE, PROP_MAX_BYTES_FOR_LEVEL_BASE_DEFAULT));
    if (val != 0) {
      opt->max_bytes_for_level_base = val;
    }
    val = std::stoll(props.GetProperty(PROP_WRITE_BUFFER_SIZE, PROP_WRITE_BUFFER_SIZE_DEFAULT));
    if (val != 0) {
      opt->write_buffer_size = val;
    }
    val = std::stoll(props.GetProperty(PROP_MAX_WRITE_BUFFER, PROP_MAX_WRITE_BUFFER_DEFAULT));
    if (val != 0) {
      opt->max_write_buffer_number = val;
    }
    val = std::stoll(props.GetProperty(PROP_COMPACTION_PRI, PROP_COMPACTION_PRI_DEFAULT));
    if (val != -1) {
      opt->compaction_pri = static_cast<rocksdb::CompactionPri>(val);
    }
    val = std::stoll(props.GetProperty(PROP_MAX_OPEN_FILES, PROP_MAX_OPEN_FILES_DEFAULT));
    if (val != 0) {
      opt->max_open_files = val;
    }

    val = std::stoll(props.GetProperty(PROP_L0_COMPACTION_TRIGGER, PROP_L0_COMPACTION_TRIGGER_DEFAULT));
    if (val != 0) {
      opt->level0_file_num_compaction_trigger = val;
    }
    val = std::stoll(props.GetProperty(PROP_L0_SLOWDOWN_TRIGGER, PROP_L0_SLOWDOWN_TRIGGER_DEFAULT));
    if (val != 0) {
      opt->level0_slowdown_writes_trigger = val;
    }
    val = std::stoll(props.GetProperty(PROP_L0_STOP_TRIGGER, PROP_L0_STOP_TRIGGER_DEFAULT));
    if (val != 0) {
      opt->level0_stop_writes_trigger = val;
    }

    opt->use_direct_io_for_flush_and_compaction = utils::StrToBool(props.GetProperty(PROP_USE_DIRECT_WRITE, PROP_USE_DIRECT_WRITE_DEFAULT));
    opt->use_direct_reads = utils::StrToBool(props.GetProperty(PROP_USE_DIRECT_READ, PROP_USE_DIRECT_READ_DEFAULT));
    opt->allow_mmap_writes = utils::StrToBool(props.GetProperty(PROP_USE_MMAP_WRITE, PROP_USE_MMAP_WRITE_DEFAULT));
    opt->allow_mmap_reads = utils::StrToBool(props.GetProperty(PROP_USE_MMAP_READ, PROP_USE_MMAP_READ_DEFAULT));

    rocksdb::BlockBasedTableOptions table_options;
    // block_size is an uncompressed data-block target in bytes, not an I/O cap.
    const std::string block_size_text = props.GetProperty(PROP_BLOCK_SIZE, PROP_BLOCK_SIZE_DEFAULT);
    uint64_t block_size = 0;
    if (block_size_text.empty() || block_size_text.find_first_not_of("0123456789") != std::string::npos)
      throw utils::Exception("rocksdb.block_size must be a positive integer byte count");
    // Validate before arithmetic, including values larger than uint64_t.
    // RocksDB's own BlockBasedTableFactory rejects values above uint32_t max.
    const uint64_t max_block_size = std::numeric_limits<uint32_t>::max();
    for (const char digit : block_size_text) {
      const uint64_t value = static_cast<uint64_t>(digit - '0');
      if (block_size > (max_block_size - value) / 10)
        throw utils::Exception("rocksdb.block_size must be between 1 and 4294967295 bytes");
      block_size = block_size * 10 + value;
    }
    if (block_size == 0)
      throw utils::Exception("rocksdb.block_size must be between 1 and 4294967295 bytes");
    table_options.block_size = block_size;
    size_t cache_size = std::stoul(props.GetProperty(PROP_CACHE_SIZE, PROP_CACHE_SIZE_DEFAULT));
    if (cache_size == 0) table_options.no_block_cache = true;
    if (cache_size > 0) {
      block_cache = rocksdb::NewLRUCache(cache_size);
      table_options.block_cache = block_cache;
    }
#if ROCKSDB_MAJOR < 8
    size_t compressed_cache_size = std::stoul(props.GetProperty(PROP_COMPRESSED_CACHE_SIZE,
                                                                PROP_COMPRESSED_CACHE_SIZE_DEFAULT));
    if (compressed_cache_size > 0) {
      block_cache_compressed = rocksdb::NewLRUCache(compressed_cache_size);
      table_options.block_cache_compressed = block_cache_compressed;
    }
#endif
    int bloom_bits = std::stoul(props.GetProperty(PROP_BLOOM_BITS, PROP_BLOOM_BITS_DEFAULT));
    if (bloom_bits > 0) {
      table_options.filter_policy.reset(rocksdb::NewBloomFilterPolicy(bloom_bits));
    }
    table_options.cache_index_and_filter_blocks = utils::StrToBool(props.GetProperty(PROP_CACHE_INDEX_AND_FILTER, PROP_CACHE_INDEX_AND_FILTER_DEFAULT));
    table_options.pin_l0_filter_and_index_blocks_in_cache = utils::StrToBool(props.GetProperty(PROP_PIN_L0_INDEX_AND_FILTER, PROP_PIN_L0_INDEX_AND_FILTER_DEFAULT));
    opt->table_factory.reset(rocksdb::NewBlockBasedTableFactory(table_options));

    // compression_per_level: comma-separated list like "lz4,lz4,zstd,zstd,zstd,zstd,zstd"
    const std::string compression_per_level_str = props.GetProperty(PROP_COMPRESSION_PER_LEVEL, PROP_COMPRESSION_PER_LEVEL_DEFAULT);
    if (!compression_per_level_str.empty()) {
      std::vector<rocksdb::CompressionType> compression_per_level;
      std::stringstream ss(compression_per_level_str);
      std::string token;
      while (std::getline(ss, token, ',')) {
        if (token == "no") compression_per_level.push_back(rocksdb::kNoCompression);
        else if (token == "snappy") compression_per_level.push_back(rocksdb::kSnappyCompression);
        else if (token == "lz4") compression_per_level.push_back(rocksdb::kLZ4Compression);
        else if (token == "zstd") compression_per_level.push_back(rocksdb::kZSTD);
        else throw utils::Exception("invalid compression_per_level token: " + token);
      }
      opt->compression_per_level = compression_per_level;
    }

    if (props.GetProperty(PROP_INCREASE_PARALLELISM, PROP_INCREASE_PARALLELISM_DEFAULT) == "true") {
      opt->IncreaseParallelism();
    }
    if (props.GetProperty(PROP_OPTIMIZE_LEVELCOMP, PROP_OPTIMIZE_LEVELCOMP_DEFAULT) == "true") {
      opt->OptimizeLevelStyleCompaction();
    }

    // simulate multiple tenants through column families

    // int tenant_count = 16;
    // assert(tenant_count > 1);
    // cf_descs->push_back(rocksdb::ColumnFamilyDescriptor(
    //   rocksdb::kDefaultColumnFamilyName, rocksdb::ColumnFamilyOptions()));
    // for (int i = 0; i < tenant_count - 1; i++) {
    //   std::string cf_name = "cf" + std::to_string(i);
    //   cf_descs->push_back(rocksdb::ColumnFamilyDescriptor(
    //     cf_name, rocksdb::ColumnFamilyOptions()));
    // }  
  }
}

void RocksdbDB::SerializeRow(const std::vector<Field> &values, std::string &data) const {
  if (values.size() != 1 || values[0].name != "field0")
    throw utils::Exception("artifact requires one field0");
  if (historical_contract_) {
    if (values[0].value.size() != 1000) throw utils::Exception("historical field0 must contain1000 bytes");
    data.clear(); data.reserve(1014);
    const auto length = [&](uint32_t value) {
      for (unsigned shift=0; shift<32; shift+=8) data.push_back(static_cast<char>((value>>shift)&255));
    };
    length(6); data.append("field0"); length(1000); data.append(values[0].value);
    return;
  }
  data = values[0].value;
}
void RocksdbDB::DeserializeRowFilter(std::vector<Field> &values, const char *p, const char *lim,
                                   const std::vector<std::string> &fields) {
  if (fields.size() != 1 || fields[0] != "field0")
    throw utils::Exception("artifact requires field0");
  DeserializeRow(values, p, lim);
}
void RocksdbDB::DeserializeRowFilter(std::vector<Field> &values, const std::string &data,
                                   const std::vector<std::string> &fields) {
  DeserializeRowFilter(values, data.data(), data.data() + data.size(), fields);
}
void RocksdbDB::DeserializeRow(std::vector<Field> &values, const char *p, const char *lim) {
  if (historical_contract_) {
    const auto length = [&]() -> uint32_t {
      if (lim-p < 4) throw utils::Exception("truncated historical row length");
      uint32_t value=0;
      for (unsigned shift=0; shift<32; shift+=8) value|=static_cast<uint32_t>(static_cast<unsigned char>(*p++))<<shift;
      return value;
    };
    const auto name_length=length();
    if (name_length != 6 || static_cast<size_t>(lim-p) < name_length)
      throw utils::Exception("invalid historical field name length");
    const std::string name(p,name_length); p+=name_length;
    const auto value_length=length();
    if (name != "field0" || value_length != 1000 || static_cast<size_t>(lim-p) != value_length)
      throw utils::Exception("invalid historical field0 payload/frame");
    values.push_back({name,std::string(p,value_length)});
    return;
  }
  values.push_back({"field0", std::string(p, lim)});
}
void RocksdbDB::DeserializeRow(std::vector<Field> &values, const std::string &data) {
  DeserializeRow(values, data.data(), data.data() + data.size());
}

DB::Status RocksdbDB::ReadSingle(const std::string &table, const std::string &key,
                                 const std::vector<std::string> *fields,
                                 std::vector<Field> &result) {
  std::string data;
  rocksdb::ReadOptions ropt;
  ropt.async_io = false;
  ropt.rate_limiter_priority = rocksdb::Env::IOPriority::IO_USER;
  rocksdb::Status s = db_->Get(ropt, key, &data);
  if (s.IsNotFound()) {
    // printf("RocksDB %d Get: key %s not found\n", this->db_id, key.c_str());
    return kNotFound;
  } else if (!s.ok()) {
    throw utils::Exception(std::string("RocksDB Get: ") + s.ToString());
  }
  // printf("RocksDB %d Get: key %s is found\n", this->db_id, key.c_str());
  if (fields != nullptr) {
    DeserializeRowFilter(result, data, *fields);
  } else {
    DeserializeRow(result, data);
    assert(result.size() == static_cast<size_t>(fieldcount_));
  }
  return kOK;
}

DB::Status RocksdbDB::ScanSingle(const std::string &table, const std::string &key, int len,
                                 const std::vector<std::string> *fields,
                                 std::vector<std::vector<Field>> &result) {
  rocksdb::ReadOptions ropt;
  ropt.async_io = false;
  ropt.rate_limiter_priority = rocksdb::Env::IOPriority::IO_USER;
  rocksdb::Iterator *db_iter = db_->NewIterator(ropt);
  db_iter->Seek(key);
  for (int i = 0; db_iter->Valid() && i < len; i++) {
    std::string data = db_iter->value().ToString();
    result.push_back(std::vector<Field>());
    std::vector<Field> &values = result.back();
    if (fields != nullptr) {
      DeserializeRowFilter(values, data, *fields);
    } else {
      DeserializeRow(values, data);
      assert(values.size() == static_cast<size_t>(fieldcount_));
    }
    db_iter->Next();
  }
  const auto status = db_iter->status();
  delete db_iter;
  if (!status.ok()) throw utils::Exception("RocksDB Iterator: " + status.ToString());
  return kOK;
}

DB::Status RocksdbDB::UpdateSingle(const std::string &table, const std::string &key,
                                 std::vector<Field> &values) {
  if (historical_contract_) {
    std::string data;
    rocksdb::ReadOptions options;
    options.async_io=false;
    options.rate_limiter_priority=rocksdb::Env::IOPriority::IO_USER;
    const auto status=db_->Get(options,key,&data);
    if (status.IsNotFound()) return kNotFound;
    if (!status.ok()) throw utils::Exception("RocksDB historical update Get: "+status.ToString());
    std::vector<Field> current;
    DeserializeRow(current,data);
    for (const auto &field : values) {
      if (field.name != "field0") throw utils::Exception("historical update requires field0");
      current[0].value=field.value;
    }
    // Deliberately retain the historical hidden Get even for a full-field
    // replacement. RMW supplies an additional explicit Read before this call.
    return InsertSingle(table,key,current);
  }
  return InsertSingle(table, key, values);
}

DB::Status RocksdbDB::MergeSingle(const std::string &table, const std::string &key,
                                  std::vector<Field> &values) {
  std::string data;
  SerializeRow(values, data);
  rocksdb::WriteOptions wopt;
  rocksdb::Status s = db_->Merge(wopt, key, data);
  if (!s.ok()) {
    throw utils::Exception(std::string("RocksDB Merge: ") + s.ToString());
  }
  return kOK;
}

DB::Status RocksdbDB::InsertSingle(const std::string &table, const std::string &key,
                                   std::vector<Field> &values) {
  std::string data;
  SerializeRow(values, data);
  rocksdb::WriteOptions wopt;
  wopt = write_options_;
  // printf("RocksDB %d Insert: key size %lu\n", this->db_id, key.size());
  rocksdb::Status s = db_->Put(wopt, key, data);
  if (!s.ok()) {
    throw utils::Exception(std::string("RocksDB Put: ") + s.ToString());
  }
  return kOK;
}

DB::Status RocksdbDB::DeleteSingle(const std::string &table, const std::string &key) {
  rocksdb::WriteOptions wopt = write_options_;
  rocksdb::Status s = db_->Delete(wopt, key);
  if (!s.ok()) {
    throw utils::Exception(std::string("RocksDB Delete: ") + s.ToString());
  }
  return kOK;
}

DB *NewRocksdbDB() {
  return new RocksdbDB;
}

const bool registered = DBFactory::RegisterDB("rocksdb", NewRocksdbDB);

} // ycsbc
