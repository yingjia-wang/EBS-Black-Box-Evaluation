//  Copyright (c) 2011-present, Facebook, Inc.  All rights reserved.
//  This source code is licensed under both the GPLv2 (found in the
//  COPYING file in the root directory) and Apache 2.0 License
//  (found in the LICENSE.Apache file in the root directory).
//
// Bandwidth-IOPS dual rate limiter.
// Implements Algorithm 1 (pre) from uc.tex: every I/O request must
// acquire both bandwidth tokens and one IOPS token before being served.
// Both inner limiters are GenericRateLimiter instances; bytes_per_sec drives
// the bandwidth limiter and iops_per_sec drives the IOPS limiter (where a
// single "byte" represents one I/O request).

#pragma once

#include <memory>

#include "rocksdb/rate_limiter.h"
#include "rocksdb/system_clock.h"

namespace ROCKSDB_NAMESPACE {

class DualRateLimiter : public RateLimiter {
 public:
  DualRateLimiter(int64_t bytes_per_sec, int64_t iops_per_sec,
                  int64_t refill_period_us, int32_t fairness,
                  RateLimiter::Mode mode, bool auto_tuned,
                  int64_t single_burst_bytes,
                  bool strict_user_priority = false);

  ~DualRateLimiter() override;

  // Dynamically update the bandwidth rate limit. The IOPS limit is left
  // unchanged; use SetIOPSPerSecond() to update it.
  void SetBytesPerSecond(int64_t bytes_per_second) override;

  // Dynamically update the IOPS rate limit.
  void SetIOPSPerSecond(int64_t iops_per_second);

  Status SetSingleBurstBytes(int64_t single_burst_bytes) override;
  bool IsIOPSRateLimited() const override { return true; }

  // Test seam: set both bucket clocks before issuing requests.
  void TEST_SetClock(std::shared_ptr<SystemClock> clock);

  using RateLimiter::Request;
  void Request(const int64_t bytes, const Env::IOPriority pri,
               Statistics* stats) override;

  int64_t GetSingleBurstBytes() const override;

  int64_t GetTotalBytesThrough(
      const Env::IOPriority pri = Env::IO_TOTAL) const override;

  int64_t GetTotalRequests(
      const Env::IOPriority pri = Env::IO_TOTAL) const override;

  Status GetTotalPendingRequests(
      int64_t* total_pending_requests,
      const Env::IOPriority pri = Env::IO_TOTAL) const override;

  int64_t GetBytesPerSecond() const override;

  // IOPS-specific accessors (not part of the RateLimiter abstract API).
  int64_t GetIOPSPerSecond() const;
  int64_t GetTotalIOPSThrough(
      const Env::IOPriority pri = Env::IO_TOTAL) const;
  int64_t GetTotalIOPSRequests(
      const Env::IOPriority pri = Env::IO_TOTAL) const;

 private:
  std::unique_ptr<RateLimiter> bw_limiter_;
  std::unique_ptr<RateLimiter> iops_limiter_;
};

}  // namespace ROCKSDB_NAMESPACE
