add_executable(vertexfs_test master_test.cpp ../src/master/master_service.cpp)
target_link_libraries(vertexfs_test PRIVATE vertexfs_proto gtest gtest_main absl::base absl::strings absl::synchronization absl::time)
add_test(NAME vertexfs_test COMMAND vertexfs_test)
