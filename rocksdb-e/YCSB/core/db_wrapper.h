//
//  db_wrapper.h
//  YCSB-cpp
//
//  Copyright (c) 2020 Youngjae Lee <ls4154.lee@gmail.com>.
//

#ifndef YCSB_C_DB_WRAPPER_H_
#define YCSB_C_DB_WRAPPER_H_

#include <string>
#include <vector>

#include "db.h"
#include "measurements.h"
#include "utils/timer.h"
#include "utils/utils.h"

namespace ycsbc {

class DBWrapper : public DB {
 public:
  DBWrapper(DB *db, Measurements *measurements, int db_id, bool owns_db = true) : db_(db), measurements_(measurements), owns_db_(owns_db) {
    if (owns_db_) db_->db_id = db_id;
  }
  ~DBWrapper() {
    if (owns_db_) delete db_;
  }
  void Init() {
    db_->Init();
  }
  void Cleanup() {
    db_->Cleanup();
  }
  Status Read(const std::string &table, const std::string &key,
              const std::vector<std::string> *fields, std::vector<Field> &result) {
    utils::Timer<uint64_t, std::nano> timer;
    timer.Start();
    Status s;
    try { s = db_->Read(table, key, fields, result); }
    catch (...) { measurements_->Report(READ_FAILED, timer.End()); throw; }
    uint64_t elapsed = timer.End();
    if (s == kOK) {
      measurements_->Report(READ, elapsed);
    } else {
      measurements_->Report(READ_FAILED, elapsed);
    }
    return s;
  }
  Status Scan(const std::string &table, const std::string &key, int record_count,
              const std::vector<std::string> *fields, std::vector<std::vector<Field>> &result) {
    utils::Timer<uint64_t, std::nano> timer;
    timer.Start();
    Status s;
    try { s = db_->Scan(table, key, record_count, fields, result); }
    catch (...) { measurements_->Report(SCAN_FAILED, timer.End()); throw; }
    uint64_t elapsed = timer.End();
    if (s == kOK) {
      measurements_->Report(SCAN, elapsed);
    } else {
      measurements_->Report(SCAN_FAILED, elapsed);
    }
    return s;
  }
  Status Update(const std::string &table, const std::string &key, std::vector<Field> &values) {
    utils::Timer<uint64_t, std::nano> timer;
    timer.Start();
    Status s;
    try { s = db_->Update(table, key, values); }
    catch (...) { measurements_->Report(UPDATE_FAILED, timer.End()); throw; }
    uint64_t elapsed = timer.End();
    if (s == kOK) {
      measurements_->Report(UPDATE, elapsed);
    } else {
      measurements_->Report(UPDATE_FAILED, elapsed);
    }
    return s;
  }
  Status Insert(const std::string &table, const std::string &key, std::vector<Field> &values) {
    utils::Timer<uint64_t, std::nano> timer;
    timer.Start();
    Status s;
    try { s = db_->Insert(table, key, values); }
    catch (...) { measurements_->Report(INSERT_FAILED, timer.End()); throw; }
    uint64_t elapsed = timer.End();
    if (s == kOK) {
      measurements_->Report(INSERT, elapsed);
    } else {
      measurements_->Report(INSERT_FAILED, elapsed);
    }
    return s;
  }
  Status Delete(const std::string &table, const std::string &key) {
    utils::Timer<uint64_t, std::nano> timer;
    timer.Start();
    Status s;
    try { s = db_->Delete(table, key); }
    catch (...) { measurements_->Report(DELETE_FAILED, timer.End()); throw; }
    uint64_t elapsed = timer.End();
    if (s == kOK) {
      measurements_->Report(DELETE, elapsed);
    } else {
      measurements_->Report(DELETE_FAILED, elapsed);
    }
    return s;
  }
  void LogStats() { db_->LogStats(); }
 private:
  DB *db_;
  Measurements *measurements_;
  bool owns_db_;
};

} // ycsbc

#endif // YCSB_C_DB_WRAPPER_H_
