# Cross toolchains for both builds. Debian bookworm's glibc is 2.36: below MPC OS 3.x's.
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
      g++-aarch64-linux-gnu gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu \
      g++-arm-linux-gnueabihf gcc-arm-linux-gnueabihf binutils-arm-linux-gnueabihf \
      cmake ninja-build make ca-certificates \
    && rm -rf /var/lib/apt/lists/*
