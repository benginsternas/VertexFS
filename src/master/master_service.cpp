// Copyright (c) 2026 Bengin Sternas.
//
// This project is licensed under the MIT License.
// See the LICENSE file in the root directory for details.
//
// VertexFS

#include "master_service.h"
#include <algorithm>
#include <grpcpp/grpcpp.h>
#include <iostream>
#include <random>

namespace vertexfs {
namespace master {

constexpr auto HEARTBEAT_TIMEOUT = std::chrono::seconds(15);
constexpr int64_t BLOCK_SIZE = 64 * 1024 * 1024; // 64 MB

MasterServiceImpl::MasterServiceImpl(int replication_factor)
    : replication_factor_(replication_factor) {}

MasterServiceImpl::~MasterServiceImpl() { StopMonitoring(); }

void MasterServiceImpl::StartMonitoring() {
  if (!running_) {
    running_ = true;
    monitor_thread_ = std::thread(&MasterServiceImpl::MonitorFleet, this);
  }
}

void MasterServiceImpl::StopMonitoring() {
  running_ = false;
  if (monitor_thread_.joinable()) {
    monitor_thread_.join();
  }
}

grpc::Status MasterServiceImpl::GetMetadata(grpc::ServerContext *context,
                                            const GetMetadataRequest *request,
                                            GetMetadataResponse *response) {
  std::lock_guard<std::mutex> lock(mu_);

  auto it = files_.find(request->filename());
  if (it == files_.end()) {
    response->set_success(false);
    response->set_error_message("File not found");
    return grpc::Status::OK;
  }

  response->set_success(true);
  response->set_total_size(it->second.total_size);

  for (const auto &block_id : it->second.block_ids) {
    auto *block_loc = response->add_blocks();
    block_loc->set_block_id(block_id);
    // Correct implementation would calculate the exact size of this chunk based
    // on index
    block_loc->set_size(std::min(BLOCK_SIZE, it->second.total_size));

    const auto &w_ips = block_locations_[block_id];
    for (const auto &w_id : w_ips) {
      if (workers_.count(w_id)) {
        block_loc->add_worker_ips(workers_[w_id].ip_address);
      }
    }
  }

  return grpc::Status::OK;
}

grpc::Status MasterServiceImpl::CreateFile(grpc::ServerContext *context,
                                           const CreateFileRequest *request,
                                           CreateFileResponse *response) {
  std::lock_guard<std::mutex> lock(mu_);

  if (files_.count(request->filename())) {
    response->set_success(false);
    response->set_error_message("File already exists");
    return grpc::Status::OK;
  }

  if (workers_.size() < replication_factor_) {
    response->set_success(false);
    response->set_error_message(
        "Not enough live workers to meet replication factor (" +
        std::to_string(workers_.size()) + "/" +
        std::to_string(replication_factor_) + ")");
    return grpc::Status::OK;
  }

  FileMetadata meta;
  meta.filename = request->filename();
  meta.total_size = request->total_size();

  int num_blocks = (request->total_size() + BLOCK_SIZE - 1) / BLOCK_SIZE;
  if (num_blocks == 0)
    num_blocks = 1; // At least one block for empty files

  for (int i = 0; i < num_blocks; ++i) {
    std::string block_id = request->filename() + "_blk" + std::to_string(i);
    meta.block_ids.push_back(block_id);

    auto alloc_workers = AllocateWorkersForBlock();
    block_locations_[block_id] = alloc_workers;

    auto *block_loc = response->add_allocated_blocks();
    block_loc->set_block_id(block_id);

    int64_t remaining_size = request->total_size() - (i * BLOCK_SIZE);
    block_loc->set_size(std::min(BLOCK_SIZE, remaining_size));

    for (const auto &w_id : alloc_workers) {
      block_loc->add_worker_ips(workers_[w_id].ip_address);
    }
  }

  files_[request->filename()] = meta;
  response->set_success(true);

  std::cout << "Metadata for file '" << request->filename() << "' created with "
            << num_blocks << " blocks." << std::endl;
  return grpc::Status::OK;
}

grpc::Status MasterServiceImpl::Heartbeat(grpc::ServerContext *context,
                                          const HeartbeatRequest *request,
                                          HeartbeatResponse *response) {
  std::lock_guard<std::mutex> lock(mu_);

  bool is_new = (workers_.count(request->worker_id()) == 0);

  auto &worker = workers_[request->worker_id()];
  worker.worker_id = request->worker_id();
  worker.ip_address = request->worker_ip();
  worker.free_space_bytes = request->free_space_bytes();
  worker.last_heartbeat = std::chrono::steady_clock::now();

  if (is_new) {
    std::cout << "New worker joined: " << worker.worker_id << " at "
              << worker.ip_address << std::endl;
  }

  response->set_success(true);
  return grpc::Status::OK;
}

grpc::Status MasterServiceImpl::ReportBlocks(grpc::ServerContext *context,
                                             const ReportBlocksRequest *request,
                                             ReportBlocksResponse *response) {
  std::lock_guard<std::mutex> lock(mu_);

  if (workers_.count(request->worker_id()) == 0) {
    response->set_success(false);
    return grpc::Status::OK;
  }

  auto &worker = workers_[request->worker_id()];
  worker.blocks.clear();

  for (const auto &blk : request->block_ids()) {
    worker.blocks.insert(blk);
    // Ensure block is tracked in global locations
    bool found = false;
    if (block_locations_.count(blk)) {
      for (const auto &w : block_locations_[blk]) {
        if (w == request->worker_id()) {
          found = true;
          break;
        }
      }
    }
    if (!found) {
      block_locations_[blk].push_back(request->worker_id());
    }
  }

  // std::cout << "Worker " << request->worker_id() << " reported " <<
  // request->block_ids_size() << " blocks." << std::endl;

  response->set_success(true);
  return grpc::Status::OK;
}

std::vector<std::string> MasterServiceImpl::AllocateWorkersForBlock() {
  // Collect available workers
  std::vector<std::string> available_workers;
  for (const auto &[id, info] : workers_) {
    available_workers.push_back(id);
  }

  // Shuffle to load balance somewhat randomly
  std::random_device rd;
  std::mt19937 g(rd());
  std::shuffle(available_workers.begin(), available_workers.end(), g);

  std::vector<std::string> allocated;
  for (size_t i = 0;
       i < std::min((size_t)replication_factor_, available_workers.size());
       ++i) {
    allocated.push_back(available_workers[i]);
  }
  return allocated;
}

void MasterServiceImpl::MonitorFleet() {
  while (running_) {
    std::this_thread::sleep_for(std::chrono::seconds(5));

    std::lock_guard<std::mutex> lock(mu_);
    auto now = std::chrono::steady_clock::now();
    std::vector<std::string> dead_workers;

    for (const auto &[id, info] : workers_) {
      if (now - info.last_heartbeat > HEARTBEAT_TIMEOUT) {
        dead_workers.push_back(id);
      }
    }

    for (const auto &id : dead_workers) {
      std::cout << "WARNING: Worker " << id
                << " timed out. Triggering fault recovery." << std::endl;
      HandleNodeFailure(id);
    }
  }
}

void MasterServiceImpl::HandleNodeFailure(const std::string &worker_id) {
  workers_.erase(worker_id);

  for (auto &[block_id, w_list] : block_locations_) {
    // Remove dead worker from block locations
    w_list.erase(std::remove(w_list.begin(), w_list.end(), worker_id),
                 w_list.end());

    if (w_list.size() < replication_factor_ && w_list.size() > 0) {
      TriggerReplication(block_id);
    } else if (w_list.size() == 0) {
      std::cerr << "CRITICAL: Quorum lost for Block " << block_id << "!"
                << std::endl;
    }
  }
}

void MasterServiceImpl::TriggerReplication(const std::string &block_id) {
  std::cout << "Triggering replication for block " << block_id
            << " to restore quorum." << std::endl;

  // Find a source worker that holds the block
  std::string source_worker_ip;
  auto &holders = block_locations_[block_id];
  for (const auto &w_id : holders) {
    if (workers_.count(w_id)) {
      source_worker_ip = workers_[w_id].ip_address;
      break;
    }
  }
  if (source_worker_ip.empty()) {
    std::cerr << "ERROR: No live source worker found for block " << block_id
              << std::endl;
    return;
  }

  // Find a target worker that does NOT hold the block
  std::string target_worker_id;
  std::string target_worker_ip;
  for (const auto &[w_id, w_info] : workers_) {
    bool already_holds = false;
    for (const auto &holder_id : holders) {
      if (holder_id == w_id) {
        already_holds = true;
        break;
      }
    }
    if (!already_holds) {
      target_worker_id = w_id;
      target_worker_ip = w_info.ip_address;
      break;
    }
  }
  if (target_worker_ip.empty()) {
    std::cerr
        << "WARNING: No available target worker for re-replication of block "
        << block_id << std::endl;
    return;
  }

  // Issue ReplicateBlock RPC to the source worker
  auto channel =
      grpc::CreateChannel(source_worker_ip, grpc::InsecureChannelCredentials());
  auto stub = WorkerService::NewStub(channel);

  grpc::ClientContext ctx;
  ReplicateBlockRequest req;
  ReplicateBlockResponse res;
  req.set_block_id(block_id);
  req.set_target_worker_ip(target_worker_ip);

  grpc::Status status = stub->ReplicateBlock(&ctx, req, &res);
  if (status.ok() && res.success()) {
    block_locations_[block_id].push_back(target_worker_id);
    std::cout << "Successfully re-replicated block " << block_id
              << " to worker " << target_worker_id << " (" << target_worker_ip
              << ")" << std::endl;
  } else {
    std::cerr << "ERROR: Failed to re-replicate block " << block_id << " to "
              << target_worker_ip << ": "
              << (status.ok() ? res.error_message() : status.error_message())
              << std::endl;
  }
}

} // namespace master
} // namespace vertexfs