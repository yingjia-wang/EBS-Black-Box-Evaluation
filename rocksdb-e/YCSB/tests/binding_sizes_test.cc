// Verify the real on-disk binding format, not just the workload's input buffers.
#include "rocksdb/rocksdb_db.h"
#include "core/core_workload.h"
#include "core/db_wrapper.h"
#include "core/measurements.h"
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace ycsbc;
void Check(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
uint64_t Metric(DB &db,const std::string &name) {
  const auto json=db.GetMetricsJSON();const auto needle="\""+name+"\":";
  const auto at=json.find(needle);Check(at!=std::string::npos,"missing binding metric");
  return std::stoull(json.substr(at+needle.size()));
}
int main(int argc, char **argv) {
  if (argc != 2) throw std::runtime_error("expected unique absolute test DB path");
  utils::Properties props;
  props.SetProperty("rocksdb.dbname", std::filesystem::absolute(argv[1]).string());
  props.SetProperty("rocksdb.destroy", "true");
  props.SetProperty("fieldcount", "1");
  props.SetProperty("rocksdb.use_direct_reads", "false");
  props.SetProperty("rocksdb.use_direct_io_for_flush_and_compaction", "false");
  std::unique_ptr<DB> binding(NewRocksdbDB()); binding->SetProps(&props); binding->Init();
  std::vector<DB::Field> value = {{"field0", std::string(1024, 'a')}};
  const std::string key = "1234567890abcdef";
  Check(binding->Insert("usertable", key, value) == DB::kOK, "insert failed");
  value[0].value.assign(1024, 'b');
  const auto normalized_reads=Metric(*binding,"number_keys_read");
  Check(binding->Update("usertable", key, value) == DB::kOK, "update failed");
  Check(Metric(*binding,"number_keys_read")==normalized_reads,"normalized UPDATE unexpectedly issued a Get");
  std::vector<DB::Field> read;
  Check(binding->Read("usertable", key, nullptr, read) == DB::kOK && read.size()==1 && read[0].value==value[0].value, "binding read differs");
  binding->Cleanup();
  rocksdb::DB *raw = nullptr; rocksdb::Options opt;
  const auto status = rocksdb::DB::Open(opt, std::filesystem::absolute(argv[1]).string(), &raw);
  Check(status.ok(), "cannot reopen test database"); std::unique_ptr<rocksdb::DB> db(raw);
  std::unique_ptr<rocksdb::Iterator> iter(db->NewIterator(rocksdb::ReadOptions())); iter->SeekToFirst();
  Check(iter->Valid() && iter->key().size()==16 && iter->value().size()==1024, "stored key/value sizes do not match contract");
  Check(iter->value().ToString()==std::string(1024,'b'), "stored value contains row metadata");
  Check(iter->status().ok(), "iterator error");
  std::cout << "RocksDB stored key=16 bytes, value=1024 raw bytes: passed\n";
  // A separate, fresh DB verifies the historical business format and the real
  // RocksDB Get/Put counts, while retaining thread-local HDR instrumentation.
  props.SetProperty("rocksdb.dbname",std::filesystem::absolute(std::string(argv[1])+"-historical").string());
  props.SetProperty("artifact.workload_contract","historical_figure_v1");
  props.SetProperty("fieldlength","1000");props.SetProperty("keylength","variable");
  props.SetProperty("recordcount","2");props.SetProperty("operationcount","1");props.SetProperty("count","1");
  props.SetProperty("readproportion","0");props.SetProperty("updateproportion","0");
  props.SetProperty("readmodifywriteproportion","1");props.SetProperty("insertorder","hashed");
  props.SetProperty("requestdistribution","uniform");props.SetProperty("readallfields","true");
  props.SetProperty("writeallfields","false");props.SetProperty("single_burst_bytes","128000");
  props.SetProperty("bytes_per_sec","104857600");props.SetProperty("iops_per_sec","100000");
  props.SetProperty("refill_period_us","1000");
  // Keep the historical128000-byte setting intact: the file-I/O helper must
  // return aligned grants for direct I/O rather than submitting128000 bytes.
  std::unique_ptr<rocksdb::RateLimiter> aligned(rocksdb::NewDualRateLimiter(
      104857600,100000,1000,10,rocksdb::RateLimiter::Mode::kAllIo,false,128000,true));
  size_t remaining=262144,submissions=0;
  while (remaining) {
    const auto grant=aligned->RequestToken(remaining,4096,rocksdb::Env::IO_USER,nullptr,
                                           rocksdb::RateLimiter::OpType::kRead);
    Check(grant>0 && grant<=remaining && grant%4096==0,"historical burst produced an unaligned direct-IO grant");
    remaining-=grant;++submissions;
  }
  Check(submissions==3 && aligned->GetTotalRequests()==3,"historical aligned chunks have wrong IOPS accounting");
  std::unique_ptr<DB> historical(NewRocksdbDB());historical->SetProps(&props);historical->Init();
  CoreWorkload load;load.Init(props,3);
  Check(load.DoInsert(*historical) && load.DoInsert(*historical),"historical load failed");
  const std::string historical_key="user312161962213042174405";
  value[0].value.assign(1000,'h');
  auto reads_before=Metric(*historical,"number_keys_read");
  auto writes_before=Metric(*historical,"number_keys_written");
  Check(historical->Update("usertable",historical_key,value)==DB::kOK,"historical UPDATE failed");
  Check(Metric(*historical,"number_keys_read")==reads_before+1,"historical UPDATE omitted its Get");
  Check(Metric(*historical,"number_keys_written")==writes_before+1,"historical UPDATE did not perform one Put");
  HdrHistogramMeasurements measurements;
  DBWrapper measured(historical.get(),&measurements,0,false);
  CoreWorkload rmw;rmw.Init(props,3);rmw.SetMeasurements(&measurements);
  reads_before=Metric(*historical,"number_keys_read");writes_before=Metric(*historical,"number_keys_written");
  Check(rmw.DoTransaction(measured),"historical RMW failed");
  Check(Metric(*historical,"number_keys_read")==reads_before+2,"historical RMW must perform two Gets");
  Check(Metric(*historical,"number_keys_written")==writes_before+1,"historical RMW must perform one Put");
  Check(measurements.TotalSamples()==3,"historical RMW lost READ/UPDATE/RMW HDR samples");
  writes_before=Metric(*historical,"number_keys_written");
  Check(historical->Update("usertable","not-present",value)==DB::kNotFound,"historical UPDATE inserted a missing key");
  Check(Metric(*historical,"number_keys_written")==writes_before,"missing historical UPDATE wrote data");
  historical->Cleanup();
  rocksdb::DB *historical_raw=nullptr;
  Check(rocksdb::DB::Open(opt,props.GetProperty("rocksdb.dbname"),&historical_raw).ok(),"cannot inspect historical DB");
  std::unique_ptr<rocksdb::DB> stored(historical_raw);
  std::string encoded;
  Check(stored->Get(rocksdb::ReadOptions(),historical_key,&encoded).ok(),"historical golden key missing");
  Check(encoded.size()==1014 && encoded.substr(4,6)=="field0","historical row does not contain1014-byte frame");
  Check(static_cast<unsigned char>(encoded[0])==6 && encoded.substr(1,3)==std::string(3,'\0') &&
        static_cast<unsigned char>(encoded[10])==232 && static_cast<unsigned char>(encoded[11])==3 &&
        encoded.substr(12,2)==std::string(2,'\0'),"historical lengths are not little-endian6/1000");
  Check(stored->Put(rocksdb::WriteOptions(),"broken",std::string(1,'\6')).ok(),"cannot write malformed native fixture");
  stored.reset();props.SetProperty("rocksdb.destroy","false");historical->Init();
  bool rejected=false;read.clear();
  try {historical->Read("usertable","broken",nullptr,read);} catch (const std::exception &) {rejected=true;}
  Check(rejected,"truncated historical framing was not rejected");
  historical->Cleanup();
  std::cout << "historical key namespace, stored1014 framing, UPDATE Get+Put, RMW twoGets+Put, bounds: passed\n";
}
