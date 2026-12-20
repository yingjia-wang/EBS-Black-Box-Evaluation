// Independent process CPU windows for phase-transition work.
#ifndef YCSB_C_PROCESS_CPU_H_
#define YCSB_C_PROCESS_CPU_H_
#include <sys/resource.h>
#include <iomanip>
#include <sstream>
#include <string>
namespace ycsbc {
inline std::string ProcessCPUJSON(const rusage &begin, const rusage &end, double wall) {
  auto seconds = [](const timeval &t) { return static_cast<double>(t.tv_sec) + t.tv_usec / 1000000.0; };
  const double user = seconds(end.ru_utime) - seconds(begin.ru_utime);
  const double system = seconds(end.ru_stime) - seconds(begin.ru_stime);
  std::ostringstream out;
  out << std::setprecision(12) << "{\"scope\":\"process\",\"user_sec\":" << user
      << ",\"system_sec\":" << system << ",\"total_sec\":" << user + system
      << ",\"wall_sec\":" << wall << ",\"core_equivalents\":" << (wall > 0 ? (user + system) / wall : 0) << '}';
  return out.str();
}
}  // namespace ycsbc
#endif
