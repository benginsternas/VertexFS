add_executable(vertexfs_master main.cpp master_service.cpp)
target_link_libraries(vertexfs_master PRIVATE vertexfs_proto absl::base absl::strings absl::synchronization absl::time)
