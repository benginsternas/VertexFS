cmake_minimum_required(VERSION 3.15)

# Try locating protobuf/grpc targets from find_package
if(TARGET protobuf::protoc AND TARGET gRPC::grpc_cpp_plugin)
    set(PROTOC_PATH protobuf::protoc)
    get_target_property(GRPC_CPP_PLUGIN gRPC::grpc_cpp_plugin LOCATION)
else()
    # Fallback to variables from find_package or FetchContent
    set(PROTOC_PATH $<TARGET_FILE:protobuf::protoc>)
    set(GRPC_CPP_PLUGIN $<TARGET_FILE:gRPC::grpc_cpp_plugin>)
endif()

set(PROTO_SRC "${CMAKE_CURRENT_SOURCE_DIR}/vertexfs.proto")
set(PROTO_PB_CPP "${CMAKE_CURRENT_BINARY_DIR}/vertexfs.pb.cc")
set(PROTO_PB_H "${CMAKE_CURRENT_BINARY_DIR}/vertexfs.pb.h")
set(PROTO_GRPC_CPP "${CMAKE_CURRENT_BINARY_DIR}/vertexfs.grpc.pb.cc")
set(PROTO_GRPC_H "${CMAKE_CURRENT_BINARY_DIR}/vertexfs.grpc.pb.h")

# Custom command to generate the grpc and pb sources
add_custom_command(
    OUTPUT "${PROTO_PB_CPP}" "${PROTO_PB_H}" "${PROTO_GRPC_CPP}" "${PROTO_GRPC_H}"
    COMMAND ${PROTOC_PATH}
    ARGS --grpc_out="${CMAKE_CURRENT_BINARY_DIR}"
         --cpp_out="${CMAKE_CURRENT_BINARY_DIR}"
         --plugin=protoc-gen-grpc="${GRPC_CPP_PLUGIN}"
         -I "${CMAKE_CURRENT_SOURCE_DIR}"
         "${PROTO_SRC}"
    DEPENDS "${PROTO_SRC}"
)

# Create a library from the generated sources
add_library(vertexfs_proto
    ${PROTO_PB_CPP}
    ${PROTO_PB_H}
    ${PROTO_GRPC_CPP}
    ${PROTO_GRPC_H}
)

# Depending on how grpc is found, it might use either gRPC::grpc++ or grpc++
if(TARGET gRPC::grpc++)
    target_link_libraries(vertexfs_proto PUBLIC gRPC::grpc++ gRPC::grpc++_reflection protobuf::libprotobuf)
else()
    target_link_libraries(vertexfs_proto PUBLIC grpc++ grpc++_reflection libprotobuf)
endif()

# Include the binary directory so dependents can #include "vertexfs.pb.h"
target_include_directories(vertexfs_proto PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")