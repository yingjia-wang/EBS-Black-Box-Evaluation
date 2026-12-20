//
//  uniform_generator.h
//  YCSB-cpp
//
//  Copyright (c) 2020 Youngjae Lee <ls4154.lee@gmail.com>.
//  Copyright (c) 2014 Jinglei Ren <jinglei@ren.systems>.
//

#ifndef YCSB_C_UNIFORM_GENERATOR_H_
#define YCSB_C_UNIFORM_GENERATOR_H_

#include "generator.h"
#include "utils/utils.h"

#include <atomic>
#include <random>

namespace ycsbc {

class UniformGenerator : public Generator<uint64_t> {
 public:
  // Both min and max are inclusive
  UniformGenerator(uint64_t min, uint64_t max) : min_(min), max_(max) { Next(); }

  uint64_t Next();
  uint64_t Last();

 private:
  uint64_t min_, max_;
  uint64_t last_int_;
};

inline uint64_t UniformGenerator::Next() {
  return last_int_ = utils::ThreadLocalUniform(min_, max_);
}

inline uint64_t UniformGenerator::Last() {
  return last_int_;
}

} // ycsbc

#endif // YCSB_C_UNIFORM_GENERATOR_H_
