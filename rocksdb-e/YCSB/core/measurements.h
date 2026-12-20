// Final measurements are read only after all client threads have joined.
#ifndef YCSB_C_MEASUREMENTS_H_
#define YCSB_C_MEASUREMENTS_H_
#include "core_workload.h"
#include "utils/properties.h"
#include <hdr/hdr_histogram.h>
#include <ostream>
namespace ycsbc {
class Measurements {
 public:
  virtual ~Measurements() = default;
  virtual void Report(Operation op, uint64_t latency_ns) = 0;
  virtual std::string GetStatusMsg(uint32_t db_id) = 0;
  virtual void Reset() = 0;
};
class HdrHistogramMeasurements final : public Measurements {
 public:
  explicit HdrHistogramMeasurements(int64_t max_ns = 3600000000000LL);
  ~HdrHistogramMeasurements() override;
  void Report(Operation op, uint64_t latency_ns) override;
  std::string GetStatusMsg(uint32_t db_id) override;
  void Reset() override;
  void Add(const HdrHistogramMeasurements &other);
  void WriteJSON(std::ostream &out) const;
  uint64_t TotalSamples() const;
  uint64_t Count(Operation op) const { return histogram_[op]->total_count; }
 private:
  hdr_histogram *histogram_[MAXOPTYPE] = {};
};
Measurements *CreateMeasurements(utils::Properties *props);
}
#endif
