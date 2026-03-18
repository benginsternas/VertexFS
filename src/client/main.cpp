// Copyright (c) 2026 Bengin Sternas.
//
// This project is licensed under the MIT License.
// See the LICENSE file in the root directory for details.
//
// VertexFS

#include "vertexfs.grpc.pb.h"
#include <grpcpp/grpcpp.h>
#include <iostream>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include <cstdlib>
#include <filesystem>
// Removed absl flags

using grpc::Channel;
using grpc::ClientContext;
using grpc::Status;
using namespace vertexfs;

class VertexFSClient {
public:
    VertexFSClient(std::shared_ptr<Channel> master_channel)
        : master_stub_(MasterService::NewStub(master_channel)) {}

    void UploadFile(const std::string& filepath) {
        if (!std::filesystem::exists(filepath)) {
            std::cerr << "File does not exist: " << filepath << std::endl;
            return;
        }
        
        std::string filename = std::filesystem::path(filepath).filename().string();
        int64_t filesize = std::filesystem::file_size(filepath);
        
        ClientContext context;
        CreateFileRequest req;
        CreateFileResponse res;
        
        req.set_filename(filename);
        req.set_total_size(filesize);
        
        std::cout << "Requesting file creation on master..." << std::endl;
        Status status = master_stub_->CreateFile(&context, req, &res);
        if (!status.ok() || !res.success()) {
            std::cerr << "Failed to allocate file on master. Error: " 
                      << res.error_message() << std::endl;
            return;
        }
        
        std::ifstream ifs(filepath, std::ios::binary);
        if (!ifs) {
            std::cerr << "Could not open local file for reading." << std::endl;
            return;
        }
        
        int block_count = 0;
        for (const auto& block : res.allocated_blocks()) {
            std::string buffer(block.size(), '\0');
            ifs.read(&buffer[0], block.size());
            
            // Upload to all assigned workers and enforce quorum
            int total_replicas = block.worker_ips_size();
            int quorum = total_replicas / 2 + 1;
            int successful_writes = 0;
            
            for (const auto& worker_ip : block.worker_ips()) {
                auto worker_ch = grpc::CreateChannel(worker_ip, grpc::InsecureChannelCredentials());
                auto worker_stub = WorkerService::NewStub(worker_ch);
                
                ClientContext w_ctx;
                StoreBlockRequest w_req;
                StoreBlockResponse w_res;
                
                w_req.set_block_id(block.block_id());
                w_req.set_data(buffer);
                
                Status w_status = worker_stub->StoreBlock(&w_ctx, w_req, &w_res);
                if (!w_status.ok() || !w_res.success()) {
                    std::cerr << "Warning: Failed to store block " << block.block_id() 
                              << " on worker " << worker_ip << std::endl;
                } else {
                    successful_writes++;
                }
            }
            
            if (successful_writes < quorum) {
                std::cerr << "Critical Error: Quorum not met for block " << block.block_id() 
                          << " (" << successful_writes << "/" << quorum << " required replicas written)" << std::endl;
                return;
            }
            
            block_count++;
            std::cout << "Uploaded block " << block_count << "/" << res.allocated_blocks_size() 
                      << " (" << block.size() << " bytes, " << successful_writes << "/" << total_replicas 
                      << " replicas, quorum=" << quorum << ")" << std::endl;
        }
        
        std::cout << "Successfully uploaded file: " << filename << std::endl;
    }

    void DownloadFile(const std::string& filename) {
        ClientContext context;
        GetMetadataRequest req;
        GetMetadataResponse res;
        
        req.set_filename(filename);
        Status status = master_stub_->GetMetadata(&context, req, &res);
        if (!status.ok() || !res.success()) {
            std::cerr << "Failed to fetch metadata. Error: " << res.error_message() << std::endl;
            return;
        }
        
        std::ofstream ofs(filename, std::ios::binary);
        if (!ofs) {
            std::cerr << "Could not open local file for writing." << std::endl;
            return;
        }
        
        int block_count = 0;
        for (const auto& block : res.blocks()) {
            bool block_downloaded = false;
            
            for (const auto& worker_ip : block.worker_ips()) {
                auto worker_ch = grpc::CreateChannel(worker_ip, grpc::InsecureChannelCredentials());
                auto worker_stub = WorkerService::NewStub(worker_ch);
                
                ClientContext w_ctx;
                ReadBlockRequest w_req;
                ReadBlockResponse w_res;
                
                w_req.set_block_id(block.block_id());
                
                Status w_status = worker_stub->ReadBlock(&w_ctx, w_req, &w_res);
                if (w_status.ok() && w_res.success()) {
                    ofs.write(w_res.data().data(), w_res.data().size());
                    block_downloaded = true;
                    break;
                }
            }
            
            if (!block_downloaded) {
                std::cerr << "Critical Error: Could not download block " << block.block_id() 
                          << " from any available workers!" << std::endl;
                return;
            }
            block_count++;
            std::cout << "Downloaded block " << block_count << "/" << res.blocks_size() << " (" << block.size() << " bytes)" << std::endl;
        }
        
        std::cout << "Successfully downloaded file to: " << filename << std::endl;
    }

private:
    std::unique_ptr<MasterService::Stub> master_stub_;
};

int main(int argc, char** argv) {
    std::string upload_file = "";
    std::string download_file = "";
    std::string master_addr = "localhost:50051";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--upload" && i + 1 < argc) {
            upload_file = argv[++i];
        } else if (arg == "--download" && i + 1 < argc) {
            download_file = argv[++i];
        } else if (arg == "--master" && i + 1 < argc) {
            master_addr = argv[++i];
        }
    }

    if (upload_file.empty() && download_file.empty()) {
        std::cerr << "Usage: client --upload <file> OR client --download <file> [--master <addr>]" << std::endl;
        return 1;
    }

    VertexFSClient client(grpc::CreateChannel(master_addr, grpc::InsecureChannelCredentials()));

    if (!upload_file.empty()) {
        client.UploadFile(upload_file);
    } else if (!download_file.empty()) {
        client.DownloadFile(download_file);
    }

    return 0;
}