// Copyright (c) 2026 Bengin Sternas.
//
// This project is licensed under the MIT License.
// See the LICENSE file in the root directory for details.
//
// VertexFS

#include "worker_service.h"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <grpcpp/ext/proto_server_reflection_plugin.h>
#include <grpcpp/grpcpp.h>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

using grpc::Channel;
using grpc::ClientContext;
using grpc::Server;
using grpc::ServerBuilder;
using grpc::Status;
using vertexfs::HeartbeatRequest;
using vertexfs::HeartbeatResponse;
using vertexfs::MasterService;
using vertexfs::ReportBlocksRequest;
using vertexfs::ReportBlocksResponse;
using vertexfs::worker::WorkerServiceImpl;

void RunHeartbeat(const std::string &master_addr, const std::string &worker_id,
                  const std::string &my_ip, const std::string &storage_dir) {
  auto channel =
      grpc::CreateChannel(master_addr, grpc::InsecureChannelCredentials());
  auto stub = MasterService::NewStub(channel);

  while (true) {
    // Send Heartbeat
    {
      ClientContext context;
      HeartbeatRequest request;
      HeartbeatResponse response;

      request.set_worker_id(worker_id);
      request.set_worker_ip(my_ip);
      request.set_free_space_bytes(100LL * 1024 * 1024 * 1024); // mock 100GB

      Status status = stub->Heartbeat(&context, request, &response);
      if (!status.ok()) {
        std::cerr << "Heartbeat failed to master: " << status.error_message()
                  << std::endl;
      }
    }

    // Send ReportBlocks
    {
      ClientContext context;
      ReportBlocksRequest request;
      ReportBlocksResponse response;

      request.set_worker_id(worker_id);
      if (std::filesystem::exists(storage_dir)) {
        for (const auto &entry :
             std::filesystem::directory_iterator(storage_dir)) {
          if (entry.is_regular_file()) {
            request.add_block_ids(entry.path().filename().string());
          }
        }
      }

      Status status = stub->ReportBlocks(&context, request, &response);
      if (!status.ok()) {
        std::cerr << "ReportBlocks failed: " << status.error_message()
                  << std::endl;
      }
    }

    std::this_thread::sleep_for(std::chrono::seconds(5));
  }
}

void RunServer() {
  std::string port = "50052";
  if (const char *env_p = std::getenv("WORKER_PORT"))
    port = env_p;

  std::string master_host = "localhost:50051";
  if (const char *env_p = std::getenv("MASTER_ADDR"))
    master_host = env_p;

  std::string my_ip = "localhost:" + port;
  if (const char *env_p = std::getenv("MY_IP"))
    my_ip = std::string(env_p);

  std::string worker_id = "worker_" + port;
  if (const char *env_p = std::getenv("WORKER_ID"))
    worker_id = env_p;

  std::string storage_dir = "/tmp/vertexfs-data-" + port;
  if (const char *env_p = std::getenv("STORAGE_DIR"))
    storage_dir = env_p;

  std::string server_address("0.0.0.0:" + port);
  WorkerServiceImpl service(storage_dir);

  grpc::EnableDefaultHealthCheckService(true);
  grpc::reflection::InitProtoReflectionServerBuilderPlugin();

  ServerBuilder builder;
  builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
  builder.RegisterService(&service);

  std::unique_ptr<Server> server(builder.BuildAndStart());
  std::cout << "VertexFS Worker Node " << worker_id << " listening on "
            << server_address << std::endl;
  std::cout << "Using storage directory: " << storage_dir << std::endl;

  std::thread heartbeat_thread(RunHeartbeat, master_host, worker_id, my_ip,
                               storage_dir);

  server->Wait();

  // Quick detach to allow quick exit, properly we would signal the loop to
  // stop.
  heartbeat_thread.detach();
}

int main(int argc, char **argv) {
  RunServer();
  return 0;
}