// Copyright (c) 2026 Bengin Sternas.
//
// This project is licensed under the MIT License.
// See the LICENSE file in the root directory for details.
//
// VertexFS

#include "master_service.h"
#include <grpcpp/ext/proto_server_reflection_plugin.h>
#include <grpcpp/grpcpp.h>
#include <iostream>
#include <memory>
#include <string>

using grpc::Server;
using grpc::ServerBuilder;
using vertexfs::master::MasterServiceImpl;

void RunServer() {
  std::string server_address("0.0.0.0:50051");
  MasterServiceImpl service(3); // replication factor = 3

  grpc::EnableDefaultHealthCheckService(true);
  grpc::reflection::InitProtoReflectionServerBuilderPlugin();

  ServerBuilder builder;
  builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
  builder.RegisterService(&service);

  std::unique_ptr<Server> server(builder.BuildAndStart());
  std::cout << "VertexFS Master Node listening on " << server_address
            << std::endl;

  service.StartMonitoring();

  server->Wait();
}

int main(int argc, char **argv) {
  RunServer();
  return 0;
}