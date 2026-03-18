# Stage 1: Build environment
FROM alpine:3.19 AS builder

RUN apk add --no-cache \
    build-base \
    cmake \
    git \
    linux-headers \
    grpc-dev \
    protobuf-dev \
    abseil-cpp-dev \
    gtest-dev \
    grpc-plugins \
    pkgconf

WORKDIR /app
COPY . .

RUN mkdir -p build && cd build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release && \
    make -j$(nproc)

# Stage 2: Minimal runtime environment
FROM alpine:3.19

RUN apk add --no-cache \
    grpc \
    grpc-cpp \
    protobuf \
    abseil-cpp \
    libstdc++

WORKDIR /app
COPY --from=builder /app/build/src/master/vertexfs_master /usr/local/bin/
COPY --from=builder /app/build/src/worker/vertexfs_worker /usr/local/bin/
COPY --from=builder /app/build/src/client/vertexfs_client /usr/local/bin/

CMD ["vertexfs_master"]