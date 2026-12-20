#include "measurements.h"
#include "utils/json.h"
#include <algorithm>
#include <iomanip>
#include <sstream>
namespace ycsbc {
HdrHistogramMeasurements::HdrHistogramMeasurements(int64_t max_ns) {
  for (int i = 0; i < MAXOPTYPE; ++i) {
    if (hdr_init(1, max_ns, 3, &histogram_[i]) != 0) {
      for (auto *h : histogram_) if (h) hdr_close(h);
      throw utils::Exception("cannot allocate HDR histogram");
    }
  }
}
HdrHistogramMeasurements::~HdrHistogramMeasurements() { for (auto *h : histogram_) hdr_close(h); }
void HdrHistogramMeasurements::Report(Operation op, uint64_t ns) {
  if (!hdr_record_value(histogram_[op], std::max<uint64_t>(1, ns)))
    throw utils::Exception("latency exceeds histogram range; refusing incomplete measurement");
}
void HdrHistogramMeasurements::Reset() { for (auto *h : histogram_) hdr_reset(h); }
void HdrHistogramMeasurements::Add(const HdrHistogramMeasurements &other) {
  for (int i = 0; i < MAXOPTYPE; ++i)
    if (hdr_add(histogram_[i], other.histogram_[i]) != 0)
      throw utils::Exception("histogram merge lost samples");
}
uint64_t HdrHistogramMeasurements::TotalSamples() const {
  uint64_t n = 0;
  for (auto *h : histogram_) n += h->total_count;
  return n;
}
std::string HdrHistogramMeasurements::GetStatusMsg(uint32_t id) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(2) << "-- db " << id;
  for (int i = 0; i < MAXOPTYPE; ++i) {
    const auto *h = histogram_[i];
    if (!h->total_count) continue;
    out << " [" << kOperationString[i] << ": Count=" << h->total_count
        << " Max=" << hdr_max(h) / 1000.0 << " Avg=" << (h->total_count ? hdr_mean(h) / 1000.0 : 0.0)
        << " 99p=" << hdr_value_at_percentile(h, 99) / 1000.0 << "]";
  }
  return out.str();
}
namespace {
void WriteLatency(std::ostream &out, const hdr_histogram *h) {
  out << "{\"count\":" << h->total_count << ",\"avg\":" << (h->total_count ? hdr_mean(h) / 1000.0 : 0.0)
      << ",\"p99\":" << hdr_value_at_percentile(h, 99) / 1000.0
      << ",\"max\":" << hdr_max(h) / 1000.0 << "}";
}
void WriteHistogram(std::ostream &out, const hdr_histogram *h) {
  out << "{\"unit\":\"ns\",\"lowest_discernible_value\":" << h->lowest_discernible_value
      << ",\"highest_trackable_value\":" << h->highest_trackable_value
      << ",\"significant_figures\":" << h->significant_figures
      << ",\"total_count\":" << h->total_count << ",\"recorded_values\":[";
  hdr_iter it;
  hdr_iter_recorded_init(&it, h);
  bool first = true;
  while (hdr_iter_next(&it)) {
    if (!first) out << ',';
    first = false;
    out << "{\"value\":" << it.value << ",\"count\":" << it.count << '}';
  }
  out << "]}";
}
}
void HdrHistogramMeasurements::WriteJSON(std::ostream &out) const {
  out << '{';
  for (int i = INSERT; i <= DELETE; ++i) {
    if (i) out << ',';
    const auto *success = histogram_[i], *failure = histogram_[i + INSERT_FAILED];
    out << utils::JsonString(kOperationString[i]) << ":{\"attempts\":"
        << success->total_count + failure->total_count << ",\"successes\":" << success->total_count
        << ",\"failures\":" << failure->total_count << ",\"latency_us\":";
    WriteLatency(out, success);
    out << ",\"histogram\":";
    WriteHistogram(out, success);
    out << ",\"failed_latency_us\":";
    WriteLatency(out, failure);
    out << ",\"failed_histogram\":";
    WriteHistogram(out, failure);
    out << '}';
  }
  out << '}';
}
Measurements *CreateMeasurements(utils::Properties *props) {
  if (props->GetProperty("measurementtype", "hdrhistogram") != "hdrhistogram")
    throw utils::Exception("this artifact requires measurementtype=hdrhistogram");
  return new HdrHistogramMeasurements();
}
}
