// Explicit business-format contracts; all command-line counts remain global.
#ifndef YCSB_C_ARTIFACT_CONTRACT_H_
#define YCSB_C_ARTIFACT_CONTRACT_H_
#include "utils/properties.h"
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace ycsbc {
inline bool HistoricalFigureContract(const utils::Properties &properties) {
  const auto mode = properties.GetProperty("artifact.workload_contract", "normalized_v1");
  if (mode != "normalized_v1" && mode != "historical_figure_v1")
    throw std::invalid_argument("unknown artifact.workload_contract: " + mode);
  return mode == "historical_figure_v1";
}

inline uint64_t GlobalThreadQuota(uint64_t total, uint64_t threads, uint64_t index) {
  if (!threads || index >= threads) throw std::invalid_argument("invalid thread partition");
  return total / threads + (index < total % threads);
}

// The historical generator accepts per-thread counts. Adapt at this boundary
// once, while retaining the global config for measurement/output validation.
inline utils::Properties ThreadWorkloadProperties(const utils::Properties &global, uint64_t index) {
  auto local = global;
  const uint64_t threads = std::stoull(global.GetProperty("count"));
  const uint64_t records = std::stoull(global.GetProperty("recordcount"));
  const uint64_t operations = std::stoull(global.GetProperty("operationcount"));
  const auto record_quota = GlobalThreadQuota(records, threads, index);
  GlobalThreadQuota(operations, threads, index);  // validate index for both totals
  if (HistoricalFigureContract(global)) {
    if (record_quota < 2) throw std::invalid_argument("historical keyspace needs at least2 records/thread");
    local.SetProperty("recordcount", std::to_string(record_quota));
    local.SetProperty("operationcount", std::to_string(GlobalThreadQuota(operations, threads, index)));
    local.SetProperty("artifact.load_start", "0");
  } else {
    const auto start = index * (records / threads) + std::min(index, records % threads);
    local.SetProperty("artifact.load_start", std::to_string(start));
  }
  return local;
}
}  // namespace ycsbc
#endif
