//
//  utils.h
//  YCSB-C
//
//  Created by Jinglei Ren on 12/5/14.
//  Copyright (c) 2014 Jinglei Ren <jinglei@ren.systems>.
//  Modifications Copyright 2023 Chengye YU <yuchengye2013 AT outlook.com>.
//

#ifndef YCSB_C_UTILS_H_
#define YCSB_C_UTILS_H_

#include <algorithm>
#include <cstdint>
#include <exception>
#include <random>
#include <locale>
#include <stdexcept>

#if defined(_MSC_VER)
#if _MSC_VER >= 1911
#define MAYBE_UNUSED [[maybe_unused]]
#else
#define MAYBE_UNUSED
#endif
#elif defined(__GNUC__)
#define MAYBE_UNUSED __attribute__ ((unused))
#endif

namespace ycsbc {

namespace utils {

const uint64_t kFNVOffsetBasis64 = 0xCBF29CE484222325ull;
const uint64_t kFNVPrime64 = 1099511628211ull;

inline uint64_t FNVHash64(uint64_t val) {
  uint64_t hash = kFNVOffsetBasis64;

  for (int i = 0; i < 8; i++) {
    uint64_t octet = val & 0x00ff;
    val = val >> 8;

    hash = hash ^ octet;
    hash = hash * kFNVPrime64;
  }
  return hash;
}

inline uint64_t Hash(uint64_t val) { return FNVHash64(val); }

// Explicit per-thread streams. No random_device or process-global rand().
inline std::mt19937_64 &ThreadLocalRandomEngine() {
  static thread_local std::mt19937_64 engine(1);
  return engine;
}
inline uint64_t MixSeed(uint64_t seed, uint64_t stream) {
  uint64_t z = seed + 0x9e3779b97f4a7c15ULL * (stream + 1);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}
inline void SeedThreadRandom(uint64_t seed) { ThreadLocalRandomEngine().seed(seed); }
inline uint64_t ThreadLocalRandomUInt64() { return ThreadLocalRandomEngine()(); }
inline uint32_t ThreadLocalRandomInt() { return static_cast<uint32_t>(ThreadLocalRandomUInt64()); }
inline uint64_t ThreadLocalUniform(uint64_t min, uint64_t max) {
  if (max < min) throw std::invalid_argument("invalid uniform range");
  uint64_t range = max - min + 1;
  if (range == 0) return ThreadLocalRandomUInt64();
  uint64_t threshold = -range % range;
  uint64_t value;
  do { value = ThreadLocalRandomUInt64(); } while (value < threshold);
  return min + value % range;
}
inline double ThreadLocalRandomDouble(double min = 0.0, double max = 1.0) {
  return min + (max - min) * (ThreadLocalRandomUInt64() >> 11) * 0x1.0p-53;
}

///
/// Returns an ASCII code that can be printed to desplay
///
inline char RandomPrintChar() {
  return static_cast<char>(ThreadLocalUniform(33, 126));
}

class Exception : public std::exception {
 public:
  Exception(const std::string &message) : message_(message) { }
  const char* what() const noexcept {
    return message_.c_str();
  }
 private:
  std::string message_;
};

inline bool StrToBool(std::string str) {
  std::transform(str.begin(), str.end(), str.begin(), ::tolower);
  if (str == "true" || str == "1") {
    return true;
  } else if (str == "false" || str == "0") {
    return false;
  } else {
    throw Exception("Invalid bool string: " + str);
  }
}

inline std::string Trim(const std::string &str) {
  auto front = std::find_if_not(str.begin(), str.end(), [](int c){ return std::isspace(c); });
  return std::string(front, std::find_if_not(str.rbegin(), std::string::const_reverse_iterator(front),
      [](int c){ return std::isspace(c); }).base());
}

} // utils

} // ycsbc

#endif // YCSB_C_UTILS_H_
