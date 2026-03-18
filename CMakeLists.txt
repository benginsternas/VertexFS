cmake_minimum_required(VERSION 3.15)
project(VertexFS CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Enable testing
enable_testing()

include(FetchContent)

# Try finding everything first (Alpine provides config files)
find_package(absl CONFIG QUIET)
if(NOT absl_FOUND)
  FetchContent_Declare(
    absl
    GIT_REPOSITORY https://github.com/abseil/abseil-cpp.git
    GIT_TAG 20240116.2
  )
  set(ABSL_PROPAGATE_CXX_STD ON)
  FetchContent_MakeAvailable(absl)
endif()

find_package(gRPC CONFIG QUIET)
find_package(Protobuf CONFIG QUIET)
if(NOT gRPC_FOUND OR NOT Protobuf_FOUND)
  FetchContent_Declare(
    grpc
    GIT_REPOSITORY https://github.com/grpc/grpc
    GIT_TAG v1.62.0
  )
  set(ABSL_ROOT_DIR ${absl_SOURCE_DIR})
  set(gRPC_INSTALL OFF CACHE BOOL "" FORCE)
  set(gRPC_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(gRPC_ABSL_PROVIDER package CACHE STRING "" FORCE)
  set(gRPC_ZLIB_PROVIDER package CACHE STRING "" FORCE)
  set(gRPC_CARES_PROVIDER package CACHE STRING "" FORCE)
  set(gRPC_RE2_PROVIDER package CACHE STRING "" FORCE)
  set(gRPC_SSL_PROVIDER package CACHE STRING "" FORCE)
  set(gRPC_PROTOBUF_PROVIDER package CACHE STRING "" FORCE)
  FetchContent_MakeAvailable(grpc)
endif()

find_package(GTest CONFIG QUIET)
if(NOT GTest_FOUND)
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  )
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

add_subdirectory(proto)
add_subdirectory(src/master)
add_subdirectory(src/worker)
add_subdirectory(src/client)
add_subdirectory(tests)