add_executable(vertexfs_worker main.cpp worker_service.cpp)
target_link_libraries(vertexfs_worker PRIVATE vertexfs_proto absl::base absl::strings absl::synchronization absl::time)
