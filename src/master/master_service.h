// Copyright (c) 2026 Bengin Sternas.
//
// This project is licensed under the MIT License.
// See the LICENSE file in the root directory for details.
//
// VertexFS

#pragma once

#include "vertexfs.grpc.pb.h"
#include <atomic>
#include <chrono>
#include <grpcpp/grpcpp.h>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vertexfs {
namespace master {

struct WorkerInfo {
  std::string worker_id;
  std::string ip_address;
  int64_t free_space_bytes;
  std::chrono::time_point<std::chrono::steady_clock> last_heartbeat;
  std::unordered_set<std::string> blocks;
};

struct FileMetadata {
  std::string filename;
  int64_t total_size;
  std::vector<std::string> block_ids;
};

class MasterServiceImpl final : public MasterService::Service {
public:
  MasterServiceImpl(int replication_factor = 3);
  ~MasterServiceImpl();

  // Client RPCs
  grpc::Status GetMetadata(grpc::ServerContext *context,
                           const GetMetadataRequest *request,
                           GetMetadataResponse *response) override;
  grpc::Status CreateFile(grpc::ServerContext *context,
                          const CreateFileRequest *request,
                          CreateFileResponse *response) override;

  // Worker RPCs
  grpc::Status Heartbeat(grpc::ServerContext *context,
                         const HeartbeatRequest *request,
                         HeartbeatResponse *response) override;
  grpc::Status ReportBlocks(grpc::ServerContext *context,
                            const ReportBlocksRequest *request,
                            ReportBlocksResponse *response) override;

  // Background thread control
  void StartMonitoring();
  void StopMonitoring();

private:
  std::mutex mu_;
  std::unordered_map<std::string, FileMetadata> files_;
  std::unordered_map<std::string, std::vector<std::string>>
      block_locations_; // block_id -> list of worker_ids
  std::unordered_map<std::string, WorkerInfo> workers_;

  int replication_factor_;
  std::atomic<bool> running_{false};
  std::thread monitor_thread_;

  // Helpers
  void MonitorFleet();
  std::vector<std::string> AllocateWorkersForBlock();
  void HandleNodeFailure(const std::string &worker_id);
  void TriggerReplication(const std::string &block_id);
};

} // namespace master
} // namespace vertexfs