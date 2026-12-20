//
//  uniform_generator.h
//  YCSB-cpp
//
//  Copyright (c) 2020 Youngjae Lee <ls4154.lee@gmail.com>.
//

#ifndef YCSB_C_RANDOM_BYTE_GENERATOR_H_
#define YCSB_C_RANDOM_BYTE_GENERATOR_H_

#include "generator.h"
#include "utils/utils.h"

#include <random>

namespace ycsbc {

class RandomByteGenerator : public Generator<char> {
 public:
  // Value patterns for the compression experiments:
  //   kRepeat6      (A): one random character repeated six times (AAAAAA).
  //   kRepeat3x2    (B): two draws, each repeated three times (AAABBB).
  //   kIndependent6 (C): six independent draws (ABCDEF).
  // All patterns use the same 32-character alphabet.
  enum class Pattern { kRepeat6, kRepeat3x2, kIndependent6 };

  explicit RandomByteGenerator(Pattern p = Pattern::kRepeat6)
      : off_(6), pattern_(p) {}

  char Next();
  char Last();

 private:
  char buf_[6];
  int off_;
  Pattern pattern_;
};

inline char RandomByteGenerator::Next() {
  if (off_ == 6) {
    int bytes = utils::ThreadLocalRandomInt();
    if (pattern_ == Pattern::kRepeat6) {
      // A: AAAAAA
      char c = static_cast<char>((bytes & 31) + ' ');
      buf_[0] = buf_[1] = buf_[2] = buf_[3] = buf_[4] = buf_[5] = c;
    } else if (pattern_ == Pattern::kRepeat3x2) {
      // B: AAABBB
      char c1 = static_cast<char>(( bytes       & 31) + ' ');
      char c2 = static_cast<char>(((bytes >> 5) & 31) + ' ');
      buf_[0] = buf_[1] = buf_[2] = c1;
      buf_[3] = buf_[4] = buf_[5] = c2;
    } else {
      // C: ABCDEF
      buf_[0] = static_cast<char>(( bytes        & 31) + ' ');
      buf_[1] = static_cast<char>(((bytes >>  5) & 31) + ' ');
      buf_[2] = static_cast<char>(((bytes >> 10) & 31) + ' ');
      buf_[3] = static_cast<char>(((bytes >> 15) & 31) + ' ');
      buf_[4] = static_cast<char>(((bytes >> 20) & 31) + ' ');
      buf_[5] = static_cast<char>(((bytes >> 25) & 31) + ' ');
    }
    off_ = 0;
  }
  return buf_[off_++];
}

inline char RandomByteGenerator::Last() {
  return buf_[(off_ - 1 + 6) % 6];
}

} // ycsbc

#endif // YCSB_C_RANDOM_BYTE_GENERATOR_H_
