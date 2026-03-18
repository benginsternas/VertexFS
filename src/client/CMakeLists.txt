add_executable(vertexfs_client main.cpp)
target_link_libraries(vertexfs_client PRIVATE vertexfs_proto absl::base absl::strings absl::time)
