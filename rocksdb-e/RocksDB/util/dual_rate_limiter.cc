//  Copyright (c) 2011-present, Facebook, Inc.  All rights reserved.
//  This source code is licensed under both the GPLv2 (found in the
//  COPYING file in the root directory) and Apache 2.0 License
//  (found in the LICENSE.Apache file in the root directory).

#include "util/dual_rate_limiter.h"

#include <algorithm>

#include "rocksdb/rate_limiter.h"
#include "util/rate_limiter_impl.h"

namespace ROCKSDB_NAMESPACE {

DualRateLimiter::DualRateLimiter(int64_t bytes_per_sec, int64_t iops_per_sec,
                                 int64_t refill_period_us, int32_t fairness,
                                 RateLimiter::Mode mode, bool auto_tuned,
                                 int64_t single_burst_bytes,
                                 bool strict_user_priority)
    : RateLimiter(mode),
      bw_limiter_(new GenericRateLimiter(
          bytes_per_sec, refill_period_us, fairness, mode,
          SystemClock::Default(), auto_tuned, single_burst_bytes,
          true /* dual_policy */, strict_user_priority)),
      iops_limiter_(new GenericRateLimiter(
          iops_per_sec, refill_period_us, fairness, mode,
          SystemClock::Default(), false /* auto_tuned */,
          1 /* one token is one submitted file I/O */,
          true /* dual_policy */, strict_user_priority)) {}

DualRateLimiter::~DualRateLimiter() = default;

void DualRateLimiter::TEST_SetClock(std::shared_ptr<SystemClock> clock) {
  static_cast<GenericRateLimiter*>(bw_limiter_.get())->TEST_SetClock(clock);
  static_cast<GenericRateLimiter*>(iops_limiter_.get())->TEST_SetClock(
      std::move(clock));
}

void DualRateLimiter::SetBytesPerSecond(int64_t bytes_per_second) {
  bw_limiter_->SetBytesPerSecond(bytes_per_second);
}

void DualRateLimiter::SetIOPSPerSecond(int64_t iops_per_second) {
  iops_limiter_->SetBytesPerSecond(iops_per_second);
}

Status DualRateLimiter::SetSingleBurstBytes(int64_t single_burst_bytes) {
  // Only apply to the bandwidth limiter; the IOPS limiter uses its own
  // burst policy internally.
  return bw_limiter_->SetSingleBurstBytes(single_burst_bytes);
}

void DualRateLimiter::Request(const int64_t bytes, const Env::IOPriority pri,
                              Statistics* stats) {
  // Algorithm 1 (pre) bandwidth-IOPS dual limiting:
  //   1) acquire `bytes` bandwidth tokens (may block),
  //   2) acquire exactly one IOPS token (may block).
  // Each acquire operation is internally blocking and atomic w.r.t. the
  // corresponding inner limiter.
  int64_t remaining = std::max<int64_t>(0, bytes);
  if (remaining == 0) return;
  // Direct I/O may require an aligned page larger than the advertised burst.
  // Acquire its byte tokens in bounded pieces, then charge exactly one IOPS
  // token for the actual file operation that follows this Request().
  while (remaining > 0) {
    const int64_t chunk = std::min(remaining, bw_limiter_->GetSingleBurstBytes());
    bw_limiter_->Request(chunk, pri, stats);
    remaining -= chunk;
  }
  iops_limiter_->Request(1, pri, stats);
}

int64_t DualRateLimiter::GetSingleBurstBytes() const {
  // The caller must respect the bandwidth-side single-burst limit. The IOPS
  // limiter always consumes exactly one token per Request so its burst size
  // is irrelevant here.
  return bw_limiter_->GetSingleBurstBytes();
}

int64_t DualRateLimiter::GetTotalBytesThrough(
    const Env::IOPriority pri) const {
  return bw_limiter_->GetTotalBytesThrough(pri);
}

int64_t DualRateLimiter::GetTotalRequests(const Env::IOPriority pri) const {
  // A byte acquisition can span multiple bursts. The IOPS bucket records
  // submitted file operations, rather than these internal byte chunks.
  return iops_limiter_->GetTotalRequests(pri);
}

Status DualRateLimiter::GetTotalPendingRequests(
    int64_t* total_pending_requests, const Env::IOPriority pri) const {
  int64_t bw_pending = 0;
  int64_t iops_pending = 0;
  Status s = bw_limiter_->GetTotalPendingRequests(&bw_pending, pri);
  if (!s.ok()) {
    return s;
  }
  s = iops_limiter_->GetTotalPendingRequests(&iops_pending, pri);
  if (!s.ok()) {
    return s;
  }
  *total_pending_requests = bw_pending + iops_pending;
  return Status::OK();
}

int64_t DualRateLimiter::GetBytesPerSecond() const {
  return bw_limiter_->GetBytesPerSecond();
}

int64_t DualRateLimiter::GetIOPSPerSecond() const {
  return iops_limiter_->GetBytesPerSecond();
}

int64_t DualRateLimiter::GetTotalIOPSThrough(const Env::IOPriority pri) const {
  // In the IOPS limiter, "bytes through" equals the number of served IOs.
  return iops_limiter_->GetTotalBytesThrough(pri);
}

int64_t DualRateLimiter::GetTotalIOPSRequests(
    const Env::IOPriority pri) const {
  return iops_limiter_->GetTotalRequests(pri);
}

RateLimiter* NewDualRateLimiter(int64_t bytes_per_sec, int64_t iops_per_sec,
                                int64_t refill_period_us, int32_t fairness,
                                RateLimiter::Mode mode, bool auto_tuned,
                                int64_t single_burst_bytes,
                                bool strict_user_priority) {
  if (bytes_per_sec <= 0 || iops_per_sec <= 0 || refill_period_us <= 0 ||
      fairness <= 0 || single_burst_bytes < 0) {
    return nullptr;
  }
  return new DualRateLimiter(bytes_per_sec, iops_per_sec, refill_period_us,
                             fairness, mode, auto_tuned, single_burst_bytes,
                             strict_user_priority);
}

}  // namespace ROCKSDB_NAMESPACE
