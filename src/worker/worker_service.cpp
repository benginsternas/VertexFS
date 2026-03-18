// Copyright (c) 2026 Bengin Sternas.
//
// This project is licensed under the MIT License.
// See the LICENSE file in the root directory for details.
//
// VertexFS

#include "worker_service.h"
#include <filesystem>
#include <fstream>
#include <iostream>

namespace vertexfs {
namespace worker {

WorkerServiceImpl::WorkerServiceImpl(const std::string &storage_dir)
    : storage_dir_(storage_dir) {
  if (!std::filesystem::exists(storage_dir_)) {
    std::filesystem::create_directories(storage_dir_);
  }
}

grpc::Status
WorkerServiceImpl::StoreBlock(grpc::ServerContext *context,
                              const vertexfs::StoreBlockRequest *request,
                              vertexfs::StoreBlockResponse *response) {
  std::string path = storage_dir_ + "/" + request->block_id();
  std::ofstream ofs(path, std::ios::binary);
  if (!ofs) {
    response->set_success(false);
    response->set_error_message("Failed to open file for writing block");
    return grpc::Status::OK;
  }

  ofs.write(request->data().data(), request->data().size());
  ofs.close();

  std::cout << "Stored block: " << request->block_id()
            << " (Size: " << request->data().size() << " bytes)" << std::endl;
  response->set_success(true);
  return grpc::Status::OK;
}

grpc::Status
WorkerServiceImpl::ReadBlock(grpc::ServerContext *context,
                             const vertexfs::ReadBlockRequest *request,
                             vertexfs::ReadBlockResponse *response) {
  std::string path = storage_dir_ + "/" + request->block_id();
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) {
    response->set_success(false);
    response->set_error_message("Block not found");
    return grpc::Status::OK;
  }

  std::streamsize size = ifs.tellg();
  ifs.seekg(0, std::ios::beg);

  std::string buffer(size, '\0');
  if (ifs.read(&buffer[0], size)) {
    response->set_success(true);
    response->set_data(buffer);
    std::cout << "Read block: " << request->block_id() << std::endl;
  } else {
    response->set_success(false);
    response->set_error_message("Failed to read block from disk");
  }

  return grpc::Status::OK;
}

grpc::Status WorkerServiceImpl::ReplicateBlock(
    grpc::ServerContext *context,
    const vertexfs::ReplicateBlockRequest *request,
    vertexfs::ReplicateBlockResponse *response) {
  std::cout << "Received ReplicateBlock command for " << request->block_id()
            << " to " << request->target_worker_ip() << std::endl;

  // 1. Read the block from local disk
  std::string path = storage_dir_ + "/" + request->block_id();
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) {
    response->set_success(false);
    response->set_error_message("Source block not found on disk: " +
                                request->block_id());
    return grpc::Status::OK;
  }

  std::streamsize size = ifs.tellg();
  ifs.seekg(0, std::ios::beg);
  std::string buffer(size, '\0');
  if (!ifs.read(&buffer[0], size)) {
    response->set_success(false);
    response->set_error_message("Failed to read source block from disk");
    return grpc::Status::OK;
  }
  ifs.close();

  // 2. Send data to target worker via gRPC StoreBlock
  auto channel = grpc::CreateChannel(request->target_worker_ip(),
                                     grpc::InsecureChannelCredentials());
  auto stub = vertexfs::WorkerService::NewStub(channel);

  grpc::ClientContext client_ctx;
  vertexfs::StoreBlockRequest store_req;
  vertexfs::StoreBlockResponse store_res;
  store_req.set_block_id(request->block_id());
  store_req.set_data(buffer);

  grpc::Status status = stub->StoreBlock(&client_ctx, store_req, &store_res);
  if (status.ok() && store_res.success()) {
    std::cout << "Successfully replicated block " << request->block_id()
              << " to " << request->target_worker_ip() << " (" << size
              << " bytes)" << std::endl;
    response->set_success(true);
  } else {
    std::string err =
        status.ok() ? store_res.error_message() : status.error_message();
    std::cerr << "Failed to replicate block " << request->block_id() << " to "
              << request->target_worker_ip() << ": " << err << std::endl;
    response->set_success(false);
    response->set_error_message("Replication failed: " + err);
  }

  return grpc::Status::OK;
}

} // namespace worker
} // namespace vertexfs