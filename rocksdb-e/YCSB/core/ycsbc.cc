// Single-RocksDB artifact driver. Counts are global, not per client thread.
#include "core_workload.h"
#include "artifact_contract.h"
#include "deadline_watchdog.h"
#include "process_cpu.h"
#include "db_wrapper.h"
#include "measurements.h"
#include "rocksdb/rocksdb_db.h"
#include "utils/json.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <sys/resource.h>
#include <cmath>
#include <cstdlib>
using ycsbc::utils::Properties;
namespace {
using Clock = std::chrono::steady_clock;
uint64_t UInt(const Properties &p, const std::string &name) {
  const auto s = p.GetProperty(name);
  if (s.empty() || s.front() == '-') throw std::runtime_error("invalid unsigned parameter: " + name);
  size_t consumed = 0;
  const auto n = std::stoull(s, &consumed);
  if (consumed != s.size()) throw std::runtime_error("invalid unsigned parameter: " + name);
  return n;
}
void Default(Properties &p, const std::string &key, const std::string &value) {
  if (!p.ContainsKey(key)) p.SetProperty(key, value);
}
void Configure(Properties &p) {
  const bool historical = ycsbc::HistoricalFigureContract(p);
  Default(p, "artifact.workload_contract", "normalized_v1");
  Default(p, "keylength", historical ? "variable" : "16");
  Default(p, "fieldlength", historical ? "1000" : "1024");
  Default(p, "artifact.phase_transition", historical ? "historical_fixed_wait" : "fixed_wait");
  Default(p, "artifact.compaction_timeout_sec", "1800");
  const std::pair<const char *, const char *> defaults[] = {
    {"recordcount", "10000000"}, {"operationcount", "5000000"}, {"count", "20"},
    {"seed", "1"}, {"keylength", "16"}, {"fieldcount", "1"}, {"fieldlength", "1024"},
    {"field_len_dist", "constant"}, {"valuebytepattern", "A"}, {"insertorder", "hashed"},
    {"readallfields", "true"}, {"writeallfields", "false"},
    {"measurementtype", "hdrhistogram"}, {"sleepafterload", "30"}, {"status.interval", "10"},
    {"rocksdb.destroy", "false"}, {"rocksdb.disable_wal", "true"}, {"rocksdb.sync", "false"},
    {"rocksdb.use_direct_reads", "true"}, {"rocksdb.use_direct_io_for_flush_and_compaction", "true"},
    {"rocksdb.cache_size", "1073741824"}, {"rocksdb.compression", "no"},
    {"rocksdb.max_background_jobs", "4"}, {"rocksdb.subcompactions", "4"},
    {"rocksdb.bloom_bits", "10"}, {"rocksdb.cache_index_and_filter_blocks", "true"},
    {"rocksdb.pin_l0_filter_and_index_blocks", "true"}, {"bytes_per_sec", "0"},
    {"iops_per_sec", "0"}, {"refill_period_us", "20000"}, {"single_burst_bytes", "131072"}};
  // Accept the historical misspelling only as an explicitly recorded alias.
  const std::string old = "rocksdb.use_direct_io_for_flush_compaction";
  const std::string canonical = "rocksdb.use_direct_io_for_flush_and_compaction";
  if (p.ContainsKey(old)) {
    if (p.ContainsKey(canonical) && p.GetProperty(canonical) != p.GetProperty(old))
      throw std::runtime_error("conflicting direct-I/O properties");
    p.SetProperty(canonical, p.GetProperty(old));
  }
  for (const auto &entry : defaults) Default(p, entry.first, entry.second);
  if (UInt(p, "count") == 0 || UInt(p, "count") > 1024 || UInt(p, "recordcount") < 2 ||
      UInt(p, "recordcount") > INT64_MAX || UInt(p, "operationcount") > INT64_MAX)
    throw std::runtime_error("invalid global counts/thread count");
  if (p.GetProperty("keylength") != (historical ? "variable" : "16") || p.GetProperty("field_len_dist") != "constant" ||
      UInt(p, "fieldlength") == 0 || UInt(p, "fieldlength") > UINT32_MAX ||
      UInt(p, "fieldcount") != 1)
    throw std::runtime_error("keylength/fieldcount/fieldlength disagree with the workload contract");
  if (historical && (UInt(p, "fieldlength") != 1000 || UInt(p, "recordcount") / UInt(p, "count") < 2))
    throw std::runtime_error("historical contract requires1000-byte payloads and at least2 records/thread");
  if (p.GetProperty("fieldnameprefix", "field") != "field")
    throw std::runtime_error("artifact requires fieldnameprefix=field");
  if (p.GetProperty("dbname", "rocksdb") != "rocksdb")
    throw std::runtime_error("artifact supports -db rocksdb only");
  if (p.ContainsKey("insertstart") && p.GetProperty("insertstart") != "0")
    throw std::runtime_error("artifact supports insertstart=0 only");
  if (p.ContainsKey("ops") || p.ContainsKey("limit.file"))
    throw std::runtime_error("foreground throttling is outside this artifact contract");
  if (UInt(p, "status.interval") == 0) throw std::runtime_error("status.interval must be positive");
  UInt(p, "sleepafterload"); UInt(p, "seed");
  const auto transition = p.GetProperty("artifact.phase_transition");
  const bool compaction_barrier = transition == "wait_for_compaction_v1";
  if (!compaction_barrier && transition != (historical ? "historical_fixed_wait" : "fixed_wait"))
    throw std::runtime_error("unknown or incompatible artifact.phase_transition");
  if (UInt(p, "artifact.compaction_timeout_sec") == 0 || UInt(p, "artifact.compaction_timeout_sec") > 86400)
    throw std::runtime_error("artifact.compaction_timeout_sec must be in [1,86400]");
  if (compaction_barrier && UInt(p, "sleepafterload") != 0)
    throw std::runtime_error("wait_for_compaction_v1 requires sleepafterload=0");
  const auto output = p.GetProperty("measurement.output");
  if (output.empty() || !std::filesystem::path(output).is_absolute())
    throw std::runtime_error("measurement.output must be an absolute file path");
  double sum = 0;
  const std::pair<const char *, const char *> proportions[] = {
    {"readproportion", "0.95"}, {"updateproportion", "0.05"}, {"insertproportion", "0"},
    {"scanproportion", "0"}, {"readmodifywriteproportion", "0"}};
  for (const auto &v : proportions) {
    Default(p, v.first, v.second);
    double x = std::stod(p.GetProperty(v.first));
    if (!std::isfinite(x) || x < 0 || x > 1) throw std::runtime_error("invalid operation proportion");
    sum += x;
  }
  if (std::abs(sum - 1.0) > 1e-9) throw std::runtime_error("operation proportions must sum to 1");
  if (historical && p.GetProperty("insertorder") != "hashed")
    throw std::runtime_error("historical figure contract requires hashed insertion");
  p.SetProperty("artifact.stored_value_bytes", std::to_string(UInt(p,"fieldlength") + (historical ? 14 : 0)));
  p.SetProperty("artifact.key_format", historical ? "user+thread-id+decimal-fnv64(variable)" :
                (p.GetProperty("insertorder") == "hashed" ? "16-byte-hex-fnv64" : "16-byte-hex-sequence"));
  p.SetProperty("artifact.keyspace", historical ? "thread_local" : "global");
  p.SetProperty("artifact.update_semantics", historical ? "get_deserialize_update_put" : "blind_put");
  p.SetProperty("artifact.rmw_semantics", historical ? "read_get_put" : "read_put");
  p.SetProperty("artifact.count_scope", "global");
  p.SetProperty("artifact.priority_policy", historical ? "historical_user_first" : "hierarchical_weighted");
  p.SetProperty("artifact.load_to_run_sequence", compaction_barrier ? "load_flush_wait_for_compaction_run" :
                (historical ? "load_wait_stats_wait3_run" : "load_stats_wait_run"));
  p.SetProperty("artifact.extra_postload_wait_sec", historical && !compaction_barrier ? "3" : "0");
  std::cout << "workload_contract=" << p.GetProperty("artifact.workload_contract")
            << " count_scope=global keyspace=" << p.GetProperty("artifact.keyspace")
            << " key_format=" << p.GetProperty("artifact.key_format")
            << " field_payload_bytes=" << p.GetProperty("fieldlength")
            << " stored_value_bytes=" << p.GetProperty("artifact.stored_value_bytes")
            << " update=" << p.GetProperty("artifact.update_semantics")
            << " rmw=" << p.GetProperty("artifact.rmw_semantics") << std::endl;
}
struct ClientResult {
  std::atomic<uint64_t> attempted{0};
  uint64_t successful = 0, failed = 0, seed = 0, fingerprint = 0;
  std::string error;
};
std::string RunPhase(ycsbc::DB &db, const Properties &config, bool load, bool progress) {
  const std::string phase = load ? "load" : "run";
  const uint64_t n = UInt(config, load ? "recordcount" : "operationcount");
  const size_t threads = UInt(config, "count");
  const uint64_t base = UInt(config, "seed");
  auto inserts = std::make_shared<ycsbc::AcknowledgedCounterGenerator>(UInt(config, "recordcount"));
  std::vector<std::unique_ptr<ycsbc::CoreWorkload>> workloads;
  std::vector<std::unique_ptr<ycsbc::HdrHistogramMeasurements>> measurements;
  std::vector<std::unique_ptr<ClientResult>> results;
  std::vector<uint64_t> quotas;
  for (size_t i = 0; i < threads; ++i) {
    Properties properties = ycsbc::ThreadWorkloadProperties(config, i);
    const uint64_t quota = ycsbc::GlobalThreadQuota(n, threads, i);
    auto result = std::make_unique<ClientResult>();
    result->seed = ycsbc::utils::MixSeed(base, (load ? 0 : threads) + i);
    ycsbc::utils::SeedThreadRandom(result->seed);
    auto wl = std::make_unique<ycsbc::CoreWorkload>();
    wl->Init(properties, static_cast<int>(i), ycsbc::HistoricalFigureContract(config) ? nullptr : inserts);
    auto ms = std::make_unique<ycsbc::HdrHistogramMeasurements>();
    wl->SetMeasurements(ms.get());
    workloads.push_back(std::move(wl)); measurements.push_back(std::move(ms));
    results.push_back(std::move(result)); quotas.push_back(quota);
  }
  std::mutex mutex;
  std::condition_variable cv;
  bool start = false, done = false;
  size_t ready = 0;
  std::vector<std::thread> workers;
  for (size_t i = 0; i < threads; ++i) {
    workers.emplace_back([&, i] {
      auto &result = *results[i];
      ycsbc::utils::SeedThreadRandom(result.seed);
      ycsbc::DBWrapper wrapper(&db, measurements[i].get(), 0, false);
      {
        std::unique_lock<std::mutex> lock(mutex);
        ++ready; cv.notify_all();
        cv.wait(lock, [&] { return start; });
      }
      for (uint64_t op = 0; op < quotas[i]; ++op) {
        ++result.attempted;
        try {
          const bool ok = load ? workloads[i]->DoInsert(wrapper) : workloads[i]->DoTransaction(wrapper);
          if (ok) ++result.successful; else ++result.failed;
        } catch (const std::exception &error) {
          ++result.failed; result.error = error.what(); break;
        } catch (...) {
          ++result.failed; result.error = "unknown client exception"; break;
        }
      }
      result.fingerprint = workloads[i]->fingerprint();
    });
  }
  std::thread reporter;
  if (progress) reporter = std::thread([&] {
    std::unique_lock<std::mutex> lock(mutex);
    while (!cv.wait_for(lock, std::chrono::seconds(UInt(config, "status.interval")), [&] { return done; })) {
      uint64_t attempted = 0;
      for (const auto &r : results) attempted += r->attempted.load();
      std::cout << phase << " progress: " << attempted << '/' << n << " attempted requests" << std::endl;
    }
  });
  std::unique_lock<std::mutex> lock(mutex);
  cv.wait(lock, [&] { return ready == threads; });
  struct rusage cpu_begin{}, cpu_end{};
  if (getrusage(RUSAGE_SELF, &cpu_begin) != 0) throw std::runtime_error("getrusage begin failed");
  const auto begin = Clock::now();
  start = true; cv.notify_all(); lock.unlock();
  for (auto &worker : workers) worker.join();
  const double runtime = std::chrono::duration<double>(Clock::now() - begin).count();
  if (getrusage(RUSAGE_SELF, &cpu_end) != 0) throw std::runtime_error("getrusage end failed");
  const auto seconds = [](const timeval &v) { return double(v.tv_sec) + double(v.tv_usec) / 1e6; };
  const double cpu_user = seconds(cpu_end.ru_utime) - seconds(cpu_begin.ru_utime);
  const double cpu_system = seconds(cpu_end.ru_stime) - seconds(cpu_begin.ru_stime);
  const double cpu_total = cpu_user + cpu_system;
  { std::lock_guard<std::mutex> guard(mutex); done = true; } cv.notify_all();
  if (reporter.joinable()) reporter.join();
  uint64_t attempted = 0, successful = 0, failed = 0;
  ycsbc::HdrHistogramMeasurements combined;
  for (size_t i = 0; i < threads; ++i) {
    attempted += results[i]->attempted.load(); successful += results[i]->successful;
    failed += results[i]->failed; combined.Add(*measurements[i]);
  }
  std::ostringstream out;
  out << std::setprecision(17) << "{\"requested_operations\":" << n
      << ",\"attempted_operations\":" << attempted << ",\"successful_operations\":" << successful
      << ",\"failed_operations\":" << failed << ",\"runtime_sec\":" << runtime
      << ",\"throughput_ops_sec\":" << successful / runtime
      << ",\"attempted_throughput_ops_sec\":" << attempted / runtime << ",\"operations\":";
  combined.WriteJSON(out);
  out << ",\"cpu\":{\"user_sec\":" << cpu_user << ",\"system_sec\":" << cpu_system
      << ",\"total_sec\":" << cpu_total << ",\"wall_sec\":" << runtime
      << ",\"core_equivalents\":" << cpu_total / runtime
      << ",\"microseconds_per_successful_operation\":" << (successful ? cpu_total * 1e6 / successful : 0.0)
      << ",\"scope\":\"entire benchmark process including background threads\"}";
  out << ",\"database_after_phase\":" << db.GetMetricsJSON() << ",\"threads\":[";
  for (size_t i = 0; i < threads; ++i) {
    if (i) out << ',';
    const auto &r = *results[i];
    const auto local = ycsbc::ThreadWorkloadProperties(config, i);
    out << "{\"id\":" << i << ",\"seed\":" << r.seed << ",\"assigned_operations\":" << quotas[i]
        << ",\"keyspace_records\":" << UInt(local,"recordcount")
        << ",\"attempted\":" << r.attempted.load()
        << ",\"successful\":" << r.successful << ",\"failed\":" << r.failed
        << ",\"request_fingerprint\":" << ycsbc::utils::JsonString(std::to_string(r.fingerprint))
        << ",\"error\":" << ycsbc::utils::JsonString(r.error) << '}';
  }
  const uint64_t expected_samples = attempted + 2 * combined.Count(ycsbc::READMODIFYWRITE);
  const bool measurement_complete = failed > 0 || combined.TotalSamples() == expected_samples;
  const bool valid = attempted == n && failed == 0 && successful == n && measurement_complete;
  out << "],\"valid\":" << (valid ? "true" : "false") << '}';
  std::cout << combined.GetStatusMsg(0) << '\n' << phase << " runtime_sec=" << runtime
            << " attempted=" << attempted << " successful=" << successful << " failed=" << failed << std::endl;
  return out.str();
}
void WriteResult(const Properties &p, const std::map<std::string, std::string> &phases,
                 const std::vector<std::string> &errors, const std::string &transition) {
  const std::filesystem::path path(p.GetProperty("measurement.output"));
  if (path.empty()) return;
  std::filesystem::create_directories(path.parent_path());
  const auto temporary = path.string() + ".tmp";
  std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
  if (!out) throw std::runtime_error("cannot open measurement output");
  out << "{\"schema_version\":1,\"status\":" << ycsbc::utils::JsonString(errors.empty() ? "ok" : "error")
      << ",\"latency_clock\":\"steady_clock\",\"key_format\":"
      << ycsbc::utils::JsonString(p.GetProperty("artifact.key_format"))
      << ",\"value_format\":" << ycsbc::utils::JsonString(ycsbc::HistoricalFigureContract(p) ?
          "field0 with little-endian name/value length framing;1000-byte payload/1014-byte stored value" :
          "single field0 stored as raw payload bytes; no row serialization overhead") << ",\"config\":{";
  bool first = true;
  for (const auto &entry : p.All()) {
    if (!first) out << ','; first = false;
    out << ycsbc::utils::JsonString(entry.first) << ':' << ycsbc::utils::JsonString(entry.second);
  }
  out << "},\"phases\":{"; first = true;
  for (const auto &phase : phases) { if (!first) out << ','; first = false; out << ycsbc::utils::JsonString(phase.first) << ':' << phase.second; }
  out << "},\"phase_transition\":" << transition << ",\"errors\":[";
  for (size_t i = 0; i < errors.size(); ++i) { if (i) out << ','; out << ycsbc::utils::JsonString(errors[i]); }
  out << "]}\n"; out.close();
  if (!out) throw std::runtime_error("cannot complete measurement output");
  std::filesystem::rename(temporary, path);
}
}
int main(int argc, const char **argv) {
  Properties p;
  bool load = false, run = false, progress = false;
  std::map<std::string, std::string> phases;
  std::vector<std::string> errors;
  std::string transition = "null";
  try {
    // Parse files first so command-line -p always overrides workload-file defaults.
    for (int i = 1; i < argc; ++i) if (std::string(argv[i]) == "-P") {
      if (++i == argc) throw std::runtime_error("-P requires a file");
      std::ifstream input(argv[i]); p.Load(input);
    }
    for (int i = 1; i < argc; ++i) {
      const std::string arg = argv[i];
      if (arg == "-load") load = true;
      else if (arg == "-run") run = true;
      else if (arg == "-s") progress = true;
      else if (arg == "-P") { ++i; }
      else if (arg == "-db" || arg == "-p") {
        if (++i == argc) throw std::runtime_error(arg + " requires a value");
        const std::string value = argv[i];
        if (arg == "-db") p.SetProperty("dbname", value);
        else {
          const auto pos = value.find('=');
          if (pos == std::string::npos || pos == 0) throw std::runtime_error("-p requires key=value");
          p.SetProperty(value.substr(0, pos), value.substr(pos + 1));
        }
      } else throw std::runtime_error("unsupported argument: " + arg);
    }
    Configure(p);
    if (!load && !run) throw std::runtime_error("specify -load and/or -run");
    const bool compaction_barrier = p.GetProperty("artifact.phase_transition") == "wait_for_compaction_v1";
    if (compaction_barrier && (!load || !run))
      throw std::runtime_error("wait_for_compaction_v1 requires combined -load -run");
    if (!load && ycsbc::utils::StrToBool(p.GetProperty("rocksdb.destroy")))
      throw std::runtime_error("-run without -load cannot destroy the database");
    std::unique_ptr<ycsbc::DB> db(ycsbc::NewRocksdbDB());
    db->SetProps(&p); db->Init();
    if (load) {
      phases["load"] = RunPhase(*db, p, true, progress);
      if (phases["load"].find("\"valid\":false") != std::string::npos)
        throw std::runtime_error("load phase failed or incomplete; run phase skipped");
      if (!compaction_barrier && !ycsbc::HistoricalFigureContract(p)) db->LogStats();
    }
    if (load && run) {
      if (compaction_barrier) {
        const auto timeout_sec = UInt(p, "artifact.compaction_timeout_sec");
        // RocksDB's timeout covers its wait loop. The outer process watchdog
        // also bounds flush scheduling, lock acquisition and evidence reads.
        // A stuck DB call cannot safely be detached and followed by Cleanup.
        // Persist the completed Load and failure identity, then exit instead.
        const auto watchdog_started = Clock::now();
        struct rusage transition_cpu_begin{};
        if (getrusage(RUSAGE_SELF, &transition_cpu_begin) != 0)
          throw std::runtime_error("cannot sample process CPU before compaction barrier watchdog");
        ycsbc::DeadlineWatchdog watchdog(std::chrono::microseconds(timeout_sec * 1000000),
            [p, phases, timeout_sec, watchdog_started, transition_cpu_begin] {
          const std::string error = "compaction barrier process watchdog expired; Run skipped";
          const double elapsed = std::chrono::duration<double>(Clock::now() - watchdog_started).count();
          struct rusage transition_cpu_end{};
          const bool cpu_valid = getrusage(RUSAGE_SELF, &transition_cpu_end) == 0;
          const std::string report = "{\"policy\":\"wait_for_compaction_v1\",\"status\":\"error\","
              "\"completed\":false,\"timeout_sec\":" + std::to_string(timeout_sec) +
              ",\"elapsed_wall_sec\":" + std::to_string(elapsed) +
              ",\"flush_status\":\"unknown_watchdog_timeout\",\"wait_status\":\"unknown_watchdog_timeout\","
              "\"before\":{},\"after\":{},\"cpu\":" +
              (cpu_valid ? ycsbc::ProcessCPUJSON(transition_cpu_begin, transition_cpu_end, elapsed) : "null") +
              ",\"error\":" + ycsbc::utils::JsonString(error) + "}";
          try { WriteResult(p, phases, {error}, report); } catch (...) {}
          std::_Exit(124);
        });
        const auto prepared = db->WaitForCompaction(timeout_sec * 1000000);
        transition = prepared.json;
        watchdog.Cancel();
        std::cout << "phase_transition=" << transition << std::endl;
        if (!prepared.completed) {
          // Closing a DB with stalled background work may itself block. Let
          // process exit release resources without an unbounded Close(). The
          // completed watchdog is canceled before either writer uses the same
          // atomic measurement output path.
          try { WriteResult(p, phases, {"compaction barrier failed; Run skipped"}, transition); }
          catch (...) { std::_Exit(2); }
          std::_Exit(1);
        }
        db->LogStats();
      } else {
        std::this_thread::sleep_for(std::chrono::seconds(UInt(p, "sleepafterload")));
        if (ycsbc::HistoricalFigureContract(p)) {
          db->LogStats();
          std::this_thread::sleep_for(std::chrono::seconds(3));
        }
      }
    } else if (load && ycsbc::HistoricalFigureContract(p)) {
      db->LogStats();
    }
    if (run) {
      phases["run"] = RunPhase(*db, p, false, progress);
      if (phases["run"].find("\"valid\":false") != std::string::npos)
        throw std::runtime_error("run phase failed or incomplete");
      db->LogStats();
    }
    db->Cleanup();
  } catch (const std::exception &error) { errors.push_back(error.what()); std::cerr << "ERROR: " << error.what() << '\n'; }
  try { WriteResult(p, phases, errors, transition); }
  catch (const std::exception &error) { std::cerr << "ERROR: " << error.what() << '\n'; return 2; }
  return errors.empty() ? 0 : 1;
}
