// Small deterministic contract checks; no cloud, SSH, or persistent database.
#include "core/core_workload.h"
#include "core/artifact_contract.h"
#include "core/db_wrapper.h"
#include "core/measurements.h"
#include <mutex>
#include <set>
#include <thread>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace ycsbc;
void Check(bool ok, const char *what) { if (!ok) throw std::runtime_error(what); }
class MemoryDB : public DB {
 public:
  explicit MemoryDB(bool historical=false) : historical_(historical) {}
  std::mutex mu;
  std::set<std::string> keys;
  Status Read(const std::string &, const std::string &key, const std::vector<std::string> *, std::vector<Field> &) override {
    std::lock_guard<std::mutex> lock(mu); return keys.count(key) ? kOK : kNotFound;
  }
  Status Scan(const std::string &, const std::string &, int, const std::vector<std::string> *, std::vector<std::vector<Field>> &) override { return kOK; }
  Status Update(const std::string &, const std::string &key, std::vector<Field> &) override {
    std::lock_guard<std::mutex> lock(mu); return keys.count(key) ? kOK : kNotFound;
  }
  Status Insert(const std::string &, const std::string &key, std::vector<Field> &v) override {
    std::lock_guard<std::mutex> lock(mu);
    Check(historical_ ? key.rfind("user",0)==0 : key.size() == 16, "key format disagrees with contract");
    Check(v.size() == 1 && v[0].value.size() == (historical_ ? 1000 : 1024), "payload size disagrees with contract");
    Check(keys.insert(key).second, "duplicate key across load partitions");
    return kOK;
  }
  Status Delete(const std::string &, const std::string &) override { return kOK; }
 private:
  bool historical_;
};
class HistoricalDB : public MemoryDB {
 public:
  HistoricalDB() : MemoryDB(true) {}
  std::set<std::string> allowed_reads;
  Status Read(const std::string &table,const std::string &key,const std::vector<std::string> *fields,std::vector<Field> &value) override {
    Check(allowed_reads.count(key),"historical worker read another thread's keyspace");
    return MemoryDB::Read(table,key,fields,value);
  }
};
class VisibleWorkload : public CoreWorkload {
 public:
  using CoreWorkload::BuildKeyName;
};
utils::Properties Properties() {
  utils::Properties p;
  p.SetProperty("recordcount", "103"); p.SetProperty("operationcount", "107");
  p.SetProperty("fieldcount", "1"); p.SetProperty("fieldlength", "1024");
  p.SetProperty("readproportion", "1"); p.SetProperty("updateproportion", "0");
  p.SetProperty("requestdistribution", "uniform");
  return p;
}
int main() {
  auto p = Properties();
  MemoryDB db;
  const size_t n = 7;
  auto counter = std::make_shared<AcknowledgedCounterGenerator>(103);
  for (size_t i = 0; i < n; ++i) {
    auto local = p;
    const auto start = i * (103 / n) + std::min<size_t>(i, 103 % n);
    local.SetProperty("artifact.load_start", std::to_string(start));
    utils::SeedThreadRandom(utils::MixSeed(123, i));
    CoreWorkload load; load.Init(local, i, counter);
    for (size_t j = 0; j < 103 / n + (i < 103 % n); ++j) Check(load.DoInsert(db), "load failed");
  }
  Check(db.keys.size() == 103, "global recordcount was multiplied by threads");
  std::vector<std::unique_ptr<HdrHistogramMeasurements>> metrics;
  std::vector<std::thread> threads;
  for (size_t i = 0; i < n; ++i) metrics.emplace_back(new HdrHistogramMeasurements);
  for (size_t i = 0; i < n; ++i) threads.emplace_back([&,i] {
    utils::SeedThreadRandom(utils::MixSeed(456, i));
    CoreWorkload run; run.Init(p, i, counter);
    DBWrapper wrapper(&db, metrics[i].get(), 0, false);
    for (size_t j = 0; j < 107 / n + (i < 107 % n); ++j) Check(run.DoTransaction(wrapper), "global read missed another thread's keys");
  });
  for (auto &t : threads) t.join();
  HdrHistogramMeasurements all;
  for (auto &m : metrics) all.Add(*m);
  Check(all.TotalSamples() == 107, "final histogram lost client samples");
  std::cout << all.GetStatusMsg(0) << '\n';
  std::ostringstream json; all.WriteJSON(json);
  Check(json.str().find("nan") == std::string::npos, "empty histogram emitted invalid JSON");
  std::cout << json.str() << '\n';
  // Uniform and Zipfian request streams must be deterministic and thread-distinct.
  for (const auto *distribution : {"uniform", "zipfian"}) {
    p.SetProperty("requestdistribution", distribution);
    uint64_t fingerprints[3];
    for (size_t i = 0; i < 3; ++i) {
      utils::SeedThreadRandom(utils::MixSeed(789, i == 2 ? 1 : 0));
      CoreWorkload run; run.Init(p, i, counter);
      for (int j = 0; j < 100; ++j) Check(run.DoTransaction(db), "seed test read missed");
      fingerprints[i] = run.fingerprint();
    }
    Check(fingerprints[0] == fingerprints[1], "same seed produced different stream");
    Check(fingerprints[0] != fingerprints[2], "different seeds produced identical stream");
  }
  p.SetProperty("requestdistribution", "latest");
  utils::SeedThreadRandom(55); CoreWorkload latest; latest.Init(p, 0, counter);
  for (int i = 0; i < 100; ++i) Check(latest.DoTransaction(db), "latest read out of global keyspace");
  HdrHistogramMeasurements failures; DBWrapper wrapper(&db, &failures, 0, false);
  std::vector<DB::Field> row;
  Check(wrapper.Read("usertable", "does-not-exist!!", nullptr, row) == DB::kNotFound, "missing key reported success");
  Check(failures.TotalSamples() == 1, "failed request missing from histogram");
  // The adapter must split global counts once, then give each historical worker
  // a local generator/ACK range and the exact old decimal key namespace.
  auto historical=Properties();
  historical.SetProperty("count","7");
  historical.SetProperty("artifact.workload_contract","historical_figure_v1");
  historical.SetProperty("keylength","variable");
  historical.SetProperty("fieldlength","1000");
  historical.SetProperty("insertorder","hashed");
  HistoricalDB hdb;
  std::vector<std::set<std::string>> namespaces(7);
  uint64_t records=0,operations=0;
  for (uint64_t i=0;i<7;++i) {
    const auto local=ThreadWorkloadProperties(historical,i);
    const auto record_quota=std::stoull(local.GetProperty("recordcount"));
    records+=record_quota; operations+=std::stoull(local.GetProperty("operationcount"));
    Check(local.GetProperty("artifact.load_start")=="0","historical load should start at local zero");
    CoreWorkload load;load.Init(local,static_cast<int>(i),counter);
    for (uint64_t j=0;j<record_quota;++j) {
      Check(load.DoInsert(hdb),"historical load failed");
      namespaces[i].insert("user"+std::to_string(i)+std::to_string(utils::Hash(j)));
    }
  }
  Check(records==103 && operations==107 && hdb.keys.size()==103,"historical adapter multiplied global counts");
  Check(hdb.keys.count("user012161962213042174405"),"historical golden decimal key changed");
  for (uint64_t i=0;i<7;++i) {
    auto local=ThreadWorkloadProperties(historical,i);
    hdb.allowed_reads=namespaces[i];
    CoreWorkload reads;reads.Init(local,static_cast<int>(i),counter);
    for (uint64_t j=0;j<GlobalThreadQuota(107,7,i);++j)
      Check(reads.DoTransaction(hdb),"historical read failed");
    local.SetProperty("readproportion","0");local.SetProperty("insertproportion","1");
    CoreWorkload inserts;inserts.Init(local,static_cast<int>(i),counter);
    Check(inserts.DoTransaction(hdb),"historical insert failed");
    Check(hdb.keys.count("user"+std::to_string(i)+std::to_string(utils::Hash(
          std::stoull(local.GetProperty("recordcount"))))),"historical transaction counter did not start after local records");
  }
  historical.SetProperty("zeropadding","25");
  VisibleWorkload padded;padded.Init(ThreadWorkloadProperties(historical,0),12);
  Check(padded.BuildKeyName(0)=="user120000012161962213042174405","historical zero padding differs from old format");
  std::cout << "core contract tests passed\n";
}
