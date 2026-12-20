// Real RocksDB preparation: flush active data, drain automatic work, and fail
// a deliberately blocked flush under the configured deadline.
#include "rocksdb/rocksdb_db.h"
#include "core/deadline_watchdog.h"
#include <rocksdb/listener.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <sys/wait.h>
#include <unistd.h>
namespace {
void Check(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
class BlockFlush : public rocksdb::EventListener {
 public:
  void OnFlushBegin(rocksdb::DB *, const rocksdb::FlushJobInfo &) override {
    std::unique_lock<std::mutex> lock(mutex_);
    entered = true;
    cv_.wait_for(lock, std::chrono::seconds(2), [&] { return released_; });
  }
  void Release() { { std::lock_guard<std::mutex> lock(mutex_); released_ = true; } cv_.notify_all(); }
  std::atomic<bool> entered{false};
 private:
  std::mutex mutex_;
  std::condition_variable cv_;
  bool released_ = false;
};
uint64_t Property(rocksdb::DB &db, const char *name) {
  uint64_t value = 0; Check(db.GetIntProperty(name, &value), "missing barrier property"); return value;
}
std::unique_ptr<rocksdb::DB> Open(const std::string &path, const rocksdb::Options &options) {
  Check(rocksdb::DestroyDB(path, options).ok(), "cannot clear owned native test fixture");
  rocksdb::DB *raw = nullptr;
  Check(rocksdb::DB::Open(options, path, &raw).ok(), "cannot create native fixture");
  return std::unique_ptr<rocksdb::DB>(raw);
}
}
int main(int argc, char **argv) {
  Check(argc == 2, "expected unique absolute test DB path");
  // Run before RocksDB creates any background thread. A real child process
  // proves a blocked caller is bounded, without terminating the test runner.
  const auto watchdog_start = std::chrono::steady_clock::now();
  const pid_t child = fork(); Check(child >= 0, "fork failed");
  if (child == 0) {
    ycsbc::DeadlineWatchdog watchdog(std::chrono::milliseconds(30), [] { std::_Exit(124); });
    std::this_thread::sleep_for(std::chrono::seconds(5)); std::_Exit(55);
  }
  int status = 0; Check(waitpid(child, &status, 0) == child, "waitpid failed");
  Check(WIFEXITED(status) && WEXITSTATUS(status) == 124, "process watchdog did not enforce timeout");
  Check(std::chrono::steady_clock::now() - watchdog_start < std::chrono::seconds(1), "process watchdog was unbounded");
  std::atomic<bool> fired{false};
  { ycsbc::DeadlineWatchdog watchdog(std::chrono::milliseconds(30), [&] { fired = true; }); watchdog.Cancel(); }
  Check(!fired, "canceled process watchdog fired");
  rocksdb::Options options; options.create_if_missing = true;
  options.write_buffer_size = 65536; options.level0_file_num_compaction_trigger = 2;
  options.max_background_jobs = 2; options.compression = rocksdb::kNoCompression;
  auto db = Open(std::filesystem::absolute(argv[1]).string(), options);
  rocksdb::WriteOptions writes; writes.disableWAL = true;
  for (int i = 0; i < 800; ++i)
    Check(db->Put(writes, std::to_string(i), std::string(1000, 'a')).ok(), "fixture Put failed");
  Check(db->Put(writes, "tail", "unflushed-tail").ok(), "tail Put failed");
  const auto ready = ycsbc::RocksDBCompactionBarrier(*db, 5000000);
  Check(ready.completed && ready.json.find("\"status\":\"complete\"") != std::string::npos,
        "barrier did not complete");
  Check(ready.json.find("\"cpu\":{\"scope\":\"process\"") != std::string::npos,
        "barrier omitted its independent process CPU window");
  for (const char *name : {"rocksdb.num-entries-active-mem-table", "rocksdb.num-entries-imm-mem-tables",
       "rocksdb.num-immutable-mem-table", "rocksdb.mem-table-flush-pending", "rocksdb.num-running-flushes",
       "rocksdb.compaction-pending", "rocksdb.num-running-compactions", "rocksdb.background-errors"})
    Check(Property(*db, name) == 0, "barrier left pending data/work");
  Check(Property(*db, "rocksdb.live-sst-files-size") > 0, "barrier left all records only in memtables");
  std::cout << "completed barrier: " << ready.json << '\n';
  db.reset();
  // A blocked background flush gives deterministic timeout evidence. Release
  // it only after the barrier has returned; no workload Run is started.
  auto listener = std::make_shared<BlockFlush>();
  options.write_buffer_size = 1048576; options.listeners.push_back(listener);
  auto blocked = Open(std::filesystem::absolute(std::string(argv[1]) + "-timeout").string(), options);
  Check(blocked->Put(writes, "unflushed", std::string(1000, 't')).ok(), "timeout fixture Put failed");
  const auto started = std::chrono::steady_clock::now();
  const auto timed = ycsbc::RocksDBCompactionBarrier(*blocked, 30000);
  listener->Release();
  Check(!timed.completed && timed.json.find("Operation timed out") != std::string::npos,
        "blocked flush did not fail with timeout evidence");
  Check(timed.json.find("\"cpu\":{\"scope\":\"process\"") != std::string::npos,
        "timed-out barrier omitted CPU evidence");
  Check(std::chrono::steady_clock::now() - started < std::chrono::seconds(1), "API timeout was unbounded");
  rocksdb::WaitForCompactOptions drain; drain.timeout = std::chrono::seconds(5);
  Check(blocked->WaitForCompact(drain).ok(), "released fixture did not drain");
  Check(blocked->PauseBackgroundWork().ok(), "cannot pause owned fixture");
  const auto paused = ycsbc::RocksDBCompactionBarrier(*blocked, 30000);
  Check(blocked->ContinueBackgroundWork().ok(), "cannot resume owned fixture");
  Check(!paused.completed && paused.json.find("Operation aborted") != std::string::npos,
        "paused background work was accepted");
  Check(blocked->WaitForCompact(drain).ok(), "resumed fixture did not drain");
  std::cout << "timeout barrier: " << timed.json << '\n'
            << "paused barrier: " << paused.json << '\n'
            << "compaction barrier flush/drain/timeout/pause/process-watchdog: passed\n";
}
