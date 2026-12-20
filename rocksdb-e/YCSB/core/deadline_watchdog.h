// Bounds phase preparation even if a RocksDB call blocks before its own timer.
#ifndef YCSB_C_DEADLINE_WATCHDOG_H_
#define YCSB_C_DEADLINE_WATCHDOG_H_
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace ycsbc {
class DeadlineWatchdog {
 public:
  DeadlineWatchdog(std::chrono::microseconds duration, std::function<void()> on_timeout)
      : deadline_(std::chrono::steady_clock::now() + duration), worker_([this, on_timeout] {
          std::unique_lock<std::mutex> lock(mutex_);
          if (!cv_.wait_until(lock, deadline_, [this] { return canceled_; })) on_timeout();
        }) {}
  DeadlineWatchdog(const DeadlineWatchdog &) = delete;
  DeadlineWatchdog &operator=(const DeadlineWatchdog &) = delete;
  void Cancel() {
    { std::lock_guard<std::mutex> lock(mutex_); canceled_ = true; }
    cv_.notify_one();
    if (worker_.joinable()) worker_.join();
  }
  ~DeadlineWatchdog() { Cancel(); }
 private:
  std::mutex mutex_;
  std::condition_variable cv_;
  bool canceled_ = false;
  std::chrono::steady_clock::time_point deadline_;
  std::thread worker_;
};
}  // namespace ycsbc
#endif
