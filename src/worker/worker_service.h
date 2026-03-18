// Copyright (c) 2026 Bengin Sternas.
//
// This project is licensed under the MIT License.
// See the LICENSE file in the root directory for details.
//
// VertexFS

#pragma once
#include <fstream>
#include <iostream>
#include <vector>

#include "vertexfs.grpc.pb.h"
#include <grpcpp/grpcpp.h>
#include <grpcpp/server_context.h>
#include <string>

namespace vertexfs {

using vertexfs::ReadBlockRequest;
using vertexfs::ReadBlockResponse;
using vertexfs::ReplicateBlockRequest;
using vertexfs::ReplicateBlockResponse;
using vertexfs::StoreBlockRequest;
using vertexfs::StoreBlockResponse;

namespace worker {

class WorkerServiceImpl final : public vertexfs::WorkerService::Service {
public:
  WorkerServiceImpl(const std::string &storage_dir);

  grpc::Status StoreBlock(grpc::ServerContext *context,
                          const vertexfs::StoreBlockRequest *request,
                          vertexfs::StoreBlockResponse *response) override;
  grpc::Status ReadBlock(grpc::ServerContext *context,
                         const vertexfs::ReadBlockRequest *request,
                         vertexfs::ReadBlockResponse *response) override;
  grpc::Status
  ReplicateBlock(grpc::ServerContext *context,
                 const vertexfs::ReplicateBlockRequest *request,
                 vertexfs::ReplicateBlockResponse *response) override;

private:
  std::string storage_dir_;
};

} // namespace worker
} // namespace vertexfs